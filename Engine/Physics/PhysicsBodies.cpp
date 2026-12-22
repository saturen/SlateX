/*
    SlateX - 2026
*/
#include "PhysicsWorld.hpp"
#include "PhysicsUtil.hpp"
#include "../FemkaDM/BasePart.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>

using namespace PhysicsUtil;

btCollisionShape* PhysicsWorld::CreateShape(BasePart* Part) const {
    Vector3 Size = Part->GetSize();
    return new btBoxShape(btVector3(Size.X * 0.5f, Size.Y * 0.5f, Size.Z * 0.5f));
}

// da ONE place a rigid body gets made - standalone parts, compound roots and
// character roots all come through here. adds it to da world, caller stores it
PhysicsBody PhysicsWorld::BuildBody(BasePart* Root, const std::vector<BasePart*>& Absorbed,
                                    bool IsCharacter, const BodySeed& Seed) {
    uint32_t RootId = Root->GetPhysId();

    PhysicsBody Pb;
    Pb.netId       = RootId;
    Pb.anchored    = Root->GetAnchored();
    Pb.isCharacter = IsCharacter;
    Pb.size        = Root->GetSize();
    Pb.canCollide  = Root->GetCanCollide();

    float Mass = Pb.anchored ? 0.f : Root->GetMass();
    btCollisionShape* RootShape = IsCharacter ? CreateCapsuleShape(Root) : CreateShape(Root);

    if (Absorbed.empty()) {
        Pb.shape = RootShape;
        m_compoundChildMap.erase(RootId);
    } else if (IsCharacter) {
        // character = ONE capsule. limbs ride along visually (absorbed offsets)
        // but have no shape and no inertia of deir own - a compound of boxes
        // wif an off-center mass was what made da body spin and fling.
        // da child map entry stays so a resize invalidates da cluster instead
        // of rebuilding da root as a limbless standalone
        Pb.shape = RootShape;
        auto& ChildMap = m_compoundChildMap[RootId];
        ChildMap.clear();
        ChildMap[0] = RootId;

        float Lowest = -Root->GetSize().Y * 0.5f; // in da root's local frame
        CFrame RootInv = Root->GetCFrame().Inverse();
        for (BasePart* Member : Absorbed) {
            CFrame LocalCf = RootInv * Member->GetCFrame();
            m_absorbed[Member->GetPhysId()] = { RootId, LocalCf };

            if (!Pb.anchored) Mass += Member->GetMass();

            // half-extent along local Y of a rotated box = row 1 of R, abs'd
            Vector3 S = Member->GetSize();
            float HalfY = 0.5f * (std::fabs(LocalCf.R[3]) * S.X
                                + std::fabs(LocalCf.R[4]) * S.Y
                                + std::fabs(LocalCf.R[5]) * S.Z);
            Lowest = std::min(Lowest, LocalCf.Position.Y - HalfY);
        }
        Pb.feetOffset = -Lowest;
    } else {
        auto* Compound = new btCompoundShape();
        btTransform Identity;
        Identity.setIdentity();
        Compound->addChildShape(Identity, RootShape);

        auto& ChildMap = m_compoundChildMap[RootId];
        ChildMap.clear();
        ChildMap[0] = RootId;
        int NextIdx = 1;

        CFrame RootInv = Root->GetCFrame().Inverse();
        for (BasePart* Member : Absorbed) {
            CFrame LocalCf = RootInv * Member->GetCFrame();
            m_absorbed[Member->GetPhysId()] = { RootId, LocalCf };

            if (!Pb.anchored) Mass += Member->GetMass();
            if (!Member->GetCanCollide()) continue; // still absorbed, just no shape

            Compound->addChildShape(ToBt(LocalCf), CreateShape(Member));
            ChildMap[NextIdx++] = Member->GetPhysId();
        }
        Pb.shape = Compound;
    }

    if (IsCharacter) Pb.capsuleHalfHeight = GetCapsuleHalfHeight(&Pb);

    btVector3 Inertia(0, 0, 0);
    if (Mass > 0.f) {
        Pb.shape->calculateLocalInertia(Mass, Inertia);
        // zero X/Z inertia = bullet's inverse inertia is 0 on dose axes, da body
        // CANT be rotated around dem by torque or contacts. only yaw is free
        if (IsCharacter) Inertia = btVector3(0.f, std::max(Inertia.y(), 0.01f), 0.f);
    }
    Pb.mass    = Mass;
    Pb.inertia = Inertia;

    btTransform StartTf = Seed.HasOld ? Seed.Transform : ToBt(Root->GetCFrame());
    auto* MotionState = new btDefaultMotionState(StartTf);
    btRigidBody::btRigidBodyConstructionInfo Ci(Mass, MotionState, Pb.shape, Inertia);

    PhysicalProperties Props = Root->GetCustomPhysicalProperties();
    Ci.m_friction    = Props.Friction;
    Ci.m_restitution = Props.Elasticity;
    Pb.friction      = Props.Friction;
    Pb.restitution   = Props.Elasticity;

    btRigidBody* Rb = new btRigidBody(Ci);
    Rb->setUserIndex(static_cast<int>(RootId));
    Rb->setLinearVelocity(Seed.HasOld ? Seed.LinVel : ToBt(Root->GetVelocity()));
    Rb->setAngularVelocity(Seed.HasOld ? Seed.AngVel : ToBt(Root->GetRotVelocity()));
    Rb->setAngularFactor(IsCharacter ? btVector3(0.f, 1.f, 0.f) : ToBt(Root->GetAngularFactor()));

    // a character inherits no tilt from da body it replaces
    if (IsCharacter) {
        Rb->setAngularVelocity(btVector3(0.f, Rb->getAngularVelocity().y(), 0.f));
    }

    if (!Pb.anchored && !IsCharacter) EnableBodyCcd(Rb);

    int Flags = Rb->getCollisionFlags();
    if (Pb.anchored)      Flags |= btCollisionObject::CF_STATIC_OBJECT;
    if (!Pb.canCollide)   Flags |= btCollisionObject::CF_NO_CONTACT_RESPONSE;

    // remote = kinematic AND mass 0. a kinematic body wif real mass lets da solver
    // shove it around, dat's da soft/mushy collision against remote parts
    if (Seed.Remote && !Pb.anchored) {
        Rb->setMassProps(0.f, btVector3(0, 0, 0));
        Flags = (Flags | btCollisionObject::CF_KINEMATIC_OBJECT) & ~btCollisionObject::CF_STATIC_OBJECT;
        Rb->setActivationState(DISABLE_DEACTIVATION);
        Pb.remote = true;
        m_remoteBodies.insert(RootId);
        m_activeTracks.insert(RootId); // present its first pose
    }
    Rb->setCollisionFlags(Flags);

    // flags BEFORE add - bullet picks da collision group from dem at add time
    m_world->addRigidBody(Rb);
    Pb.rigidBody = Rb;

    // born in agreement wif da part, first update must not read it as a teleport
    Pb.syncedCf     = Root->GetCFrame();
    Pb.syncedVel    = Root->GetVelocity();
    Pb.syncedRotVel = Root->GetRotVelocity();
    Pb.hasSyncedCf  = true;
    return Pb;
}

void PhysicsWorld::RebuildStandalone(BasePart* Part, PhysicsBody& Body) {
    uint32_t Id = Body.netId;

    BodySeed Seed;
    Seed.Remote = Body.remote;
    bool WasCharacter = Body.isCharacter;

    DestroyBody(&Body);
    m_bodies[Id] = BuildBody(Part, {}, WasCharacter, Seed);
}

void PhysicsWorld::SyncPart(BasePart* Part, bool Remote) {
    if (!m_initialized) return;

    uint32_t Id = Part->GetPhysId();
    if (m_absorbed.find(Id) != m_absorbed.end()) return;

    auto It = m_bodies.find(Id);
    if (It == m_bodies.end()) {
        BodySeed Seed;
        Seed.Remote = Remote;
        m_bodies[Id] = BuildBody(Part, {}, false, Seed);
        return;
    }

    if (!It->second.rigidBody) return;

    // only touch da toggle when it really flips (saves a map lookup per body per step)
    bool WantRemote = Remote && !Part->GetAnchored();
    if (It->second.remote != WantRemote) SetBodyRemote(Id, WantRemote);

    // remote bodies just follow net samples, so per-step property polling is
    // wasted work (da bulk of da client's sync cost). still catch da changes
    // dat need a rebuild: anchored flip or a resize
    PhysicsBody& Body = It->second;
    if (Body.remote && Body.anchored == Part->GetAnchored()
        && Part->GetSize().Distance(Body.size) <= 0.001f)
        return;

    UpdateBodyFromPart(Part, Body);
}

void PhysicsWorld::UpdateBodyFromPart(BasePart* Part, PhysicsBody& Body) {
    btRigidBody* Rb = Body.rigidBody;
    uint32_t Id = Body.netId;

    // shape-affecting changes - standalone rebuilds right now, compound roots
    // just invalidate da cluster signature so da next assembly sync redoes dem
    Vector3 Size = Part->GetSize();
    bool SizeChanged = Size.Distance(Body.size) > 0.001f;
    if (Body.anchored != Part->GetAnchored() || SizeChanged) {
        if (m_compoundChildMap.find(Id) != m_compoundChildMap.end()) {
            m_clusterSignatures.erase(Id);
            Body.size = Size;
        } else {
            RebuildStandalone(Part, Body);
            return;
        }
    }

    PhysicalProperties Props = Part->GetCustomPhysicalProperties();
    if (Props.Friction != Body.friction) {
        Rb->setFriction(Props.Friction);
        Body.friction = Props.Friction;
    }
    if (Props.Elasticity != Body.restitution) {
        Rb->setRestitution(Props.Elasticity);
        Body.restitution = Props.Elasticity;
    }

    bool CanCollide = Part->GetCanCollide();
    if (CanCollide != Body.canCollide) {
        int Flags = Rb->getCollisionFlags();
        if (CanCollide) Flags &= ~btCollisionObject::CF_NO_CONTACT_RESPONSE;
        else            Flags |= btCollisionObject::CF_NO_CONTACT_RESPONSE;
        Rb->setCollisionFlags(Flags);
        Body.canCollide = CanCollide;
    }

    CFrame PartCf = Part->GetCFrame();

    if (Body.anchored) {
        bool Moved = Body.syncedCf.Position.Distance(PartCf.Position) > kPoseEpsilon
                  || Body.syncedCf.RotationDifference(PartCf) > kPoseEpsilon;
        if (Moved) {
            SetBodyPose(Rb, PartCf);
            m_world->updateSingleAabb(Rb);
            Body.syncedCf = PartCf;
        }
        return;
    }

    // forces own character roots, remote bodies get driven by da net samples
    if (Body.isCharacter) { Rb->activate(true); return; }
    if (Body.remote) return;

    // AUTHORITY: if da part still matches da pose we agreed on, physics owns da
    // body and we stay hands off. part differs = someting external moved it
    // (script CFrame set, owner update) = real teleport
    Vector3 PartVel    = Part->GetVelocity();
    Vector3 PartRotVel = Part->GetRotVelocity();

    bool PartUntouched = Body.hasSyncedCf
        && Body.syncedCf.Position.Distance(PartCf.Position) < 0.001f
        && Body.syncedCf.RotationDifference(PartCf) < 0.001f;

    if (PartUntouched) {
        // Part.Velocity set from Lua still has to reach da body
        if ((PartVel - Body.syncedVel).Magnitude() > 0.001f) {
            Rb->setLinearVelocity(ToBt(PartVel));
            Body.syncedVel = PartVel;
            Rb->activate(true);
        }
        if ((PartRotVel - Body.syncedRotVel).Magnitude() > 0.001f) {
            Rb->setAngularVelocity(ToBt(PartRotVel));
            Body.syncedRotVel = PartRotVel;
            Rb->activate(true);
        }
        Rb->setAngularFactor(ToBt(Part->GetAngularFactor()));
        return;
    }

    float PosDiff = Body.syncedCf.Position.Distance(PartCf.Position);

    SetBodyPose(Rb, PartCf);
    Rb->setLinearVelocity(btVector3(0, 0, 0));
    Rb->setAngularVelocity(btVector3(0, 0, 0));
    Rb->setAngularFactor(ToBt(Part->GetAngularFactor()));
    Rb->activate(true);
    m_world->updateSingleAabb(Rb);

    Body.syncedCf     = PartCf;
    Body.syncedVel    = Vector3::Zero();
    Body.syncedRotVel = Vector3::Zero();
    Body.hasSyncedCf  = true;

    std::cout << "[Physics Teleport] " << Part->GetName()
              << " Id=" << Id << " PosDiff=" << PosDiff << "\n";
}

void PhysicsWorld::RemovePart(BasePart* Part) {
    if (!m_initialized) return;

    uint32_t Id = Part->GetPhysId();
    m_netTracks.erase(Id);
    m_activeTracks.erase(Id);

    if (m_absorbed.erase(Id) > 0) return;

    auto It = m_bodies.find(Id);
    if (It == m_bodies.end()) return;

    DestroyBody(&It->second);
    m_bodies.erase(It);
    m_clusterSignatures.erase(Id);
    m_clusterWasCharacter.erase(Id);
}

void PhysicsWorld::PruneMissing(const std::unordered_map<uint32_t, BasePart*>& StillTracked) {
    std::vector<uint32_t> Dead;

    for (auto& [Id, Body] : m_bodies)
        if (StillTracked.find(Id) == StillTracked.end()) Dead.push_back(Id);
    for (uint32_t Id : Dead) {
        DestroyBody(&m_bodies[Id]);
        m_bodies.erase(Id);
        m_clusterSignatures.erase(Id);
        m_clusterWasCharacter.erase(Id);
    }

    Dead.clear();
    for (auto& [Id, Info] : m_absorbed)
        if (StillTracked.find(Id) == StillTracked.end()) Dead.push_back(Id);
    for (uint32_t Id : Dead) m_absorbed.erase(Id);

    // tracks of dead parts, and of absorbed ones (dey get a derived pose, never samples)
    Dead.clear();
    for (auto& [Id, Track] : m_netTracks)
        if (StillTracked.find(Id) == StillTracked.end() || m_absorbed.find(Id) != m_absorbed.end())
            Dead.push_back(Id);
    for (uint32_t Id : Dead) { m_netTracks.erase(Id); m_activeTracks.erase(Id); }
}