/*
    SlateX - 2026
*/
#include "PhysicsWorld.hpp"
#include "PhysicsUtil.hpp"
#include "../FemkaDM/BasePart.hpp"
#include "../FemkaDM/Humanoid.hpp"
#include <algorithm>
#include <cmath>

using namespace PhysicsUtil;

namespace {

constexpr float kMaxSpeed = 250.f; // anyting faster is a solver explosion, not a character

// da body must never tilt or carry a crazy velocity, whatever da solver did
// last step. runs BEFORE da forces so every step starts from a sane state
void KeepUpright(btRigidBody* Rb) {
    btVector3 Lin = Rb->getLinearVelocity();
    btVector3 Ang = Rb->getAngularVelocity();

    bool Bad = !std::isfinite(Lin.x()) || !std::isfinite(Lin.y()) || !std::isfinite(Lin.z())
            || !std::isfinite(Ang.x()) || !std::isfinite(Ang.y()) || !std::isfinite(Ang.z());
    if (Bad) {
        Rb->setLinearVelocity(btVector3(0, 0, 0));
        Rb->setAngularVelocity(btVector3(0, 0, 0));
        return;
    }

    float Speed = Lin.length();
    if (Speed > kMaxSpeed)
        Rb->setLinearVelocity(Lin * (kMaxSpeed / Speed));

    // only yaw spin is allowed
    Rb->setAngularVelocity(btVector3(0.f, Ang.y(), 0.f));

    // tilted at all? rebuild da basis from da yaw alone
    btTransform T = Rb->getWorldTransform();
    const btMatrix3x3& B = T.getBasis();
    if (B[1].y() < 0.9999f) {
        float Yaw = std::atan2(B[0].z(), B[0].x());
        T.setBasis(btMatrix3x3(btQuaternion(btVector3(0.f, 1.f, 0.f), Yaw)));
        Rb->setWorldTransform(T);
        if (Rb->getMotionState()) Rb->getMotionState()->setWorldTransform(T);
    }
}

} // namespace

btCollisionShape* PhysicsWorld::CreateCapsuleShape(BasePart* Part) const {
    Vector3 Size = Part->GetSize();
    float Radius = std::max(Size.X, Size.Z) * 0.5f;
    float Height = std::max(0.f, Size.Y - 2.f * Radius); // too short = plain sphere
    return new btCapsuleShape(Radius, Height);
}

// hemisphere + half cylinder. capsule is child 0 when da root is a compound
float PhysicsWorld::GetCapsuleHalfHeight(const PhysicsBody* Body) const {
    if (!Body || !Body->shape) return 1.0f;

    const btCollisionShape* Shape = Body->shape;
    if (Shape->getShapeType() == COMPOUND_SHAPE_PROXYTYPE) {
        auto* Compound = static_cast<const btCompoundShape*>(Shape);
        if (Compound->getNumChildShapes() == 0) return 1.0f;
        Shape = Compound->getChildShape(0);
    }

    // type tags instead of dynamic_cast, same reason as everywhere else
    if (Shape->getShapeType() == CAPSULE_SHAPE_PROXYTYPE) {
        auto* Cap = static_cast<const btCapsuleShape*>(Shape);
        return Cap->getHalfHeight() + Cap->getRadius();
    }
    if (Shape->getShapeType() == BOX_SHAPE_PROXYTYPE) {
        auto* Box = static_cast<const btBoxShape*>(Shape);
        return Box->getHalfExtentsWithMargin().y();
    }
    return 1.0f;
}

bool PhysicsWorld::RaycastFloor(uint32_t RootId, const Vector3& Origin,
                                float MaxDistance, FloorInfo& Out) const {
    if (!m_initialized || MaxDistance <= 0.f) return false;

    btVector3 From = ToBt(Origin);
    btVector3 To   = From + btVector3(0.f, -MaxDistance, 0.f);

    const btCollisionObject* IgnoreObj = nullptr;
    auto It = m_bodies.find(RootId);
    if (It != m_bodies.end()) IgnoreObj = It->second.rigidBody;

    IgnoreBodyRayCallback Callback(From, To, IgnoreObj);
    m_world->rayTest(From, To, Callback);

    if (!Callback.hasHit()) {
        Out.hasFloor = false;
        return false;
    }

    Out.hasFloor   = true;
    Out.floorObj   = const_cast<btCollisionObject*>(Callback.m_collisionObject);
    Out.hitPoint   = FromBt(Callback.m_hitPointWorld);
    Out.hitNormal  = FromBt(Callback.m_hitNormalWorld);
    Out.distance   = Origin.Distance(Out.hitPoint);
    Out.floorNetId = static_cast<uint32_t>(Out.floorObj->getUserIndex());

    Out.friction = 0.5f;
    Out.floorVel = Vector3::Zero();
    if (auto* FloorRb = btRigidBody::upcast(Out.floorObj)) {
        Out.friction = FloorRb->getFriction();
        Out.floorVel = FromBt(FloorRb->getLinearVelocity());
    }
    return true;
}

// ONE capsule (limbs are visual only, see BuildBody), yaw-only inertia.
// altitude PD + horizontal PD + turn torque + jump, all as forces. runs
// BEFORE Step, bullet does gravity/collision/integration.
// "grounded" is just "did da ray hit someting", no heuristics
void PhysicsWorld::ApplyCharacterForces(uint32_t RootId, Humanoid* Hum, float FixedDt) {
    auto BodyIt = m_bodies.find(RootId);
    if (BodyIt == m_bodies.end() || !BodyIt->second.rigidBody) return;

    PhysicsBody& Pb = BodyIt->second;
    if (Pb.remote || Pb.anchored) return;
    btRigidBody* Root = Pb.rigidBody;

    // every controller below uses an IMPLICIT update (accel / (1 + D*dt + P*dt^2)),
    // so any gains are stable at any dt. da old explicit PD with P=2500, D=100
    // had a discrete eigenvalue at -1.017 at dt=1/60: unstable. dat's da
    // hop-hop-hop. dese gains are just "how snappy", not "how close to da edge"
    constexpr float kAltitudeP      = 900.f;  // w = 30 rad/s
    constexpr float kAltitudeD      = 72.f;   // slightly over critical
    constexpr float kMaxAltAccel    = 2000.f; // total, gravity feedforward included
    constexpr float kMoveP          = 100.f;
    constexpr float kTurnP          = 200.f;  // rad/s^2 per rad, scaled by inertia below
    constexpr float kTurnD          = 20.f;
    constexpr float kMaxGroundForce = 1e5f;
    constexpr float kMaxAirForce    = 1e4f;
    constexpr float kAirAccel       = 60.f;   // studs/s^2 of air steering, tweak for more/less air control
    constexpr float kJumpMaxTime    = 0.5f;
    constexpr float kCeilingCheck   = 0.5f;
    constexpr float kFloorCheckExtra = 0.3f;
    constexpr float kFeetSkin       = 0.1f;   // feet hover dis far above da floor
    constexpr float kPi             = 3.14159265f;

    KeepUpright(Root);

    btTransform RootTf = Root->getWorldTransform();
    Vector3 RootPos = FromBt(RootTf.getOrigin());
    Vector3 RootVel = FromBt(Root->getLinearVelocity());
    float   Mass    = Root->getInvMass() > 0.f ? 1.f / Root->getInvMass() : 1.f;
    float   Iy      = Pb.inertia.y() > 0.f ? Pb.inertia.y() : 1.f;
    float   CapHalfH = GetCapsuleHalfHeight(&Pb);

    // wif limbs: put da LOWEST limb point on da floor. without: old HipHeight rule
    float Hover = Pb.feetOffset > 0.f
        ? std::max(Pb.feetOffset + kFeetSkin, CapHalfH)
        : CapHalfH + Hum->GetHipHeight();

    float RayDist = Hover + kFloorCheckExtra;
    FloorInfo Floor;
    RaycastFloor(RootId, RootPos, RayDist + 2.f, Floor);

    bool Grounded = Floor.hasFloor && Floor.distance <= RayDist + 0.1f;
    Hum->SetGrounded(Grounded);
    Hum->TickJumpForgiveness(FixedDt, Grounded);

    // equal and opposite push on whatever we stand on, so dynamic floors feel us
    btRigidBody* FloorRb = Floor.floorObj ? btRigidBody::upcast(Floor.floorObj) : nullptr;
    auto PushFloor = [&](const btVector3& Force) {
        if (!FloorRb || FloorRb->getInvMass() <= 0.f) return;
        btVector3 RelPos = ToBt(Floor.hitPoint) - FloorRb->getCenterOfMassPosition();
        FloorRb->applyForce(-Force, RelPos);
    };

    // --- jump start ---
    // held Space = autojump on every landing (always, no setting needed). buffer
    // covers a press just before landing, coyote one just after an edge.
    // sets Vy straight to JumpPower (impulse = da missing delta) so da hop
    // height doesnt depend on da old Vy
    if (!Hum->IsJumping() && !Hum->GetIsDead()
        && (Hum->GetJump() || Hum->HasBufferedJump())
        && Hum->CanJumpWithCoyote(Grounded)) {
        float TargetVy = Hum->GetJumpPower() + (Grounded ? Floor.floorVel.Y : 0.f);
        float DeltaVy  = TargetVy - RootVel.Y;
        if (DeltaVy > 0.f) {
            Root->applyCentralImpulse(btVector3(0.f, Mass * DeltaVy, 0.f));
            if (Grounded) {
                btVector3 Imp(0.f, -Mass * DeltaVy, 0.f);
                if (FloorRb && FloorRb->getInvMass() > 0.f)
                    FloorRb->applyImpulse(Imp, ToBt(Floor.hitPoint) - FloorRb->getCenterOfMassPosition());
            }
        }
        Hum->StartJump(kJumpMaxTime);
        Hum->ConsumeJumpBuffer();
        Hum->ConsumeCoyote();
    }

    // --- altitude: hold Hover above da floor ---
    // gravity feedforward carries da weight (no sag, no fight wif da spring),
    // da implicit spring/damper only corrects da error. no hold while jumping:
    // da jump force owns da Y axis, holding altitude dere just fights it
    if (Grounded && !Hum->IsJumping()) {
        float HeightAboveFloor = RootPos.Y - Floor.hitPoint.Y;
        float AltError = Hover - HeightAboveFloor;
        float Denom = 1.f + kAltitudeD * FixedDt + kAltitudeP * FixedDt * FixedDt;
        float YAccel = std::fabs(m_gravity)
                     + (kAltitudeP * AltError - kAltitudeD * (RootVel.Y - Floor.floorVel.Y)) / Denom;
        YAccel = std::min(YAccel, kMaxAltAccel);

        if (YAccel > 0.f) {
            btVector3 Force(0.f, Mass * YAccel, 0.f);
            Root->applyCentralForce(Force);
            PushFloor(Force);
        }
    }

    // --- horizontal movement ---
    Vector3 MoveDir = Hum->GetMoveDirection();
    Vector3 HorzAccel(0.f, 0.f, 0.f);

    // bhop: da takeoff tick already counts as air, so ground drag doesnt eat da speed
    const bool Bhop     = Hum->GetBunnihop();
    const bool OnGround = Grounded && !(Bhop && Hum->IsJumping());

    if (OnGround) {
        Vector3 DesiredVel = Floor.floorVel + MoveDir * Hum->GetWalkSpeed();
        // implicit: da plain kMoveP * dv overshot ~67% every step at dt=1/60 (jittery speed)
        Vector3 DesiredAccel = (kMoveP / (1.f + kMoveP * FixedDt)) * (DesiredVel - RootVel);
        HorzAccel = Vector3(DesiredAccel.X, 0.f, DesiredAccel.Z);
    } else if (MoveDir.Magnitude() > 0.001f) {
        // air never brakes (da old pull-to-desired ate da run speed on every hop).
        // input only adds speed along da wish dir, capped at WalkSpeed -- dat per-
        // direction cap is exactly what lets strafing gain total speed (quake style)
        Vector3 WishDir = Vector3(MoveDir.X, 0.f, MoveDir.Z).Normalized();
        float CurAlong = RootVel.X * WishDir.X + RootVel.Z * WishDir.Z;
        float AddSpeed = Hum->GetWalkSpeed() - CurAlong;
        if (AddSpeed > 0.f)
            HorzAccel = WishDir * (std::min(kAirAccel * FixedDt, AddSpeed) / FixedDt);

        // no Bunnihop = plain steering: can turn, cant gain. total horizontal
        // speed never ends up above max(WalkSpeed, what we already had)
        if (!Bhop) {
            Vector3 HorzVel(RootVel.X, 0.f, RootVel.Z);
            Vector3 NewVel = HorzVel + HorzAccel * FixedDt;
            float Cap = std::max(Hum->GetWalkSpeed(), HorzVel.Magnitude());
            if (NewVel.Magnitude() > Cap) NewVel = NewVel.Normalized() * Cap;
            HorzAccel = (NewVel - HorzVel) * (1.f / FixedDt);
        }
    }

    float MaxF = OnGround ? kMaxGroundForce : kMaxAirForce;
    if (HorzAccel.Magnitude() > MaxF) HorzAccel = HorzAccel.Normalized() * MaxF;

    Vector3 MoveForce = Mass * HorzAccel;
    if (OnGround) {
        MoveForce.X *= Floor.friction;
        MoveForce.Z *= Floor.friction;
    }
    Root->applyCentralForce(ToBt(MoveForce));
    if (OnGround) PushFloor(ToBt(MoveForce));

    // --- turn torque, scaled by da yaw inertia so mass doesnt matter ---
    const btMatrix3x3& Basis = RootTf.getBasis();
    float CurrentYaw = std::atan2(Basis.getRow(0).z(), Basis.getRow(0).x());
    float YawDelta = Hum->GetCurrentYaw() - CurrentYaw;
    while (YawDelta > kPi)  YawDelta -= 2.f * kPi;
    while (YawDelta < -kPi) YawDelta += 2.f * kPi;
    float TurnDenom = 1.f + kTurnD * FixedDt + kTurnP * FixedDt * FixedDt;
    float AngAccel = (kTurnP * YawDelta - kTurnD * Root->getAngularVelocity().y()) / TurnDenom;
    Root->applyTorque(btVector3(0.f, Iy * AngAccel, 0.f));

    // (jump START lives above da altitude block, see dere)

    if (Hum->IsJumping()) {
        Hum->TickJumpTimer(FixedDt);
        float Vy = Root->getLinearVelocity().y(); // fresh, da impulse just changed it

        btVector3 CeilFrom = ToBt(RootPos);
        btVector3 CeilTo   = CeilFrom + btVector3(0.f, CapHalfH + kCeilingCheck, 0.f);
        IgnoreBodyRayCallback CeilCb(CeilFrom, CeilTo, Root);
        m_world->rayTest(CeilFrom, CeilTo, CeilCb);

        // jump is over once we stop rising (or bonk da ceiling / timer runs out)
        if (Vy <= 0.f || Hum->JumpTimerExpired() || CeilCb.hasHit())
            Hum->StopJump();
    }

    Root->activate(true);
}