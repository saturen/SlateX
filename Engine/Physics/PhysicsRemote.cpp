/*
    SlateX - 2026
*/
#include "PhysicsWorld.hpp"
#include "PhysicsUtil.hpp"
#include "../FemkaDM/BasePart.hpp"

using namespace PhysicsUtil;

namespace {

// picks da pose to show at RenderT out of da sample buffer. linear between
// neighbors, holds oldest/newest at da edges, NEVER extrapolates. a big gap
// between neighbors is a server teleport, so cut instead of gliding across da map
bool SampleTrack(NetTrack& Track, double RenderT, CFrame& Out) {
    auto& S = Track.Samples;
    if (S.empty()) return false;

    // anyting dat's fully behind RenderT except da last one before it is dead weight
    while (S.size() > 2 && RenderT > S[1].Time) S.pop_front();

    if (RenderT <= S.front().Time) { Out = S.front().Cf; return true; }
    if (RenderT >= S.back().Time)  { Out = S.back().Cf;  return true; }

    // size >= 2 and RenderT is strictly inside, so da bracket is always [0],[1]
    const NetSample& A = S[0];
    const NetSample& B = S[1];
    double Span = B.Time - A.Time;
    float  T = Span > 1e-9 ? static_cast<float>((RenderT - A.Time) / Span) : 1.f;

    if (A.Cf.Position.Distance(B.Cf.Position) > kRemoteSnapDist)
        Out = T > 0.5f ? B.Cf : A.Cf;
    else
        Out = LerpCFrame(A.Cf, B.Cf, T);
    return true;
}

bool SamePose(const CFrame& A, const CFrame& B, float Eps = kPoseEpsilon) {
    return A.Position.Distance(B.Position) <= Eps
        && A.RotationDifference(B) <= Eps;
}

} // namespace

// THE fix for da client/server "epilepsy" war. da old code re-read da part's
// CFrame every substep and stored it as a network sample - but da part's CFrame
// is also where da interpolated pose gets WRITTEN, so da buffer filled up wif
// our own output mixed in wif da real server poses. samples now come from
// exactly one place: da replicator, at da moment a packet lands
bool PhysicsWorld::PushNetworkPose(uint32_t PhysId, const CFrame& Pose) {
    if (!m_initialized || PhysId == 0) return false;

    NetTrack& Track = m_netTracks[PhysId];
    double Now = NowSec();

    if (Track.Samples.empty() || !SamePose(Track.Samples.back().Cf, Pose)) {
        Track.Samples.push_back({ Now, Pose });

        while (Track.Samples.size() > 2 &&
               (Now - Track.Samples.front().Time > kSampleMaxAgeSec ||
                Track.Samples.size() > kSampleMaxCount))
            Track.Samples.pop_front();

        // new data = dis part has some interpolating to do again
        m_activeTracks.insert(PhysId);
    }

    // only clients interpolate. server keeps da raw pose in da part (it has to,
    // dat's what gets replicated to everyone else)
    if (m_isServer) return false;
    auto It = m_bodies.find(PhysId);
    return It != m_bodies.end() && It->second.remote;
}

void PhysicsWorld::SetBodyRemote(uint32_t PhysId, bool Remote) {
    auto It = m_bodies.find(PhysId);
    if (It == m_bodies.end()) return;

    PhysicsBody& Body = It->second;
    if (Body.remote == Remote || !Body.rigidBody) return;
    if (Body.anchored) return;

    btRigidBody* Rb = Body.rigidBody;

    // mass + flags changes need da body out of da world, and re-adding it
    // also re-picks da collision group (kinematic and dynamic get different ones)
    m_world->removeRigidBody(Rb);

    CFrame Pose = BodyPose(Body);
    int Flags = Rb->getCollisionFlags();

    if (Remote) {
        Rb->setMassProps(0.f, btVector3(0, 0, 0));
        Flags |= btCollisionObject::CF_KINEMATIC_OBJECT;
        Rb->setCollisionFlags(Flags);
        Rb->setActivationState(DISABLE_DEACTIVATION);
    } else {
        Rb->setMassProps(Body.mass, Body.inertia);
        Flags &= ~btCollisionObject::CF_KINEMATIC_OBJECT;
        Rb->setCollisionFlags(Flags);
        Rb->forceActivationState(ACTIVE_TAG);
    }

    Rb->setLinearVelocity(btVector3(0, 0, 0));
    Rb->setAngularVelocity(btVector3(0, 0, 0));
    m_world->addRigidBody(Rb);
    Rb->activate(true);

    // handoff: local sim starts from wherever da visual was, velocity pokes
    // (syncedVel = 0) pick up da last replicated Velocity on da next update
    if (Remote) { m_remoteBodies.insert(PhysId); m_activeTracks.insert(PhysId); }
    else        { m_remoteBodies.erase(PhysId);  m_activeTracks.erase(PhysId);  }

    Body.remote       = Remote;
    Body.syncedCf     = Pose;
    Body.syncedVel    = Vector3::Zero();
    Body.syncedRotVel = Vector3::Zero();
    Body.hasSyncedCf  = true;
}

void PhysicsWorld::TeleportRemoteBody(uint32_t PhysId, const CFrame& NewCFrame) {
    auto It = m_bodies.find(PhysId);
    if (It == m_bodies.end() || !It->second.rigidBody) return;

    SetBodyPose(It->second.rigidBody, NewCFrame);
    It->second.rigidBody->setLinearVelocity(btVector3(0, 0, 0));
    It->second.rigidBody->setAngularVelocity(btVector3(0, 0, 0));
    It->second.rigidBody->activate(true);
    m_netTracks.erase(PhysId);
}

// kinematic bodies follow da pose we RENDER, so what you touch is what you see
void PhysicsWorld::DriveRemoteBodies(const std::unordered_map<uint32_t, BasePart*>& TrackedParts, bool Snap) {
    if (!m_initialized) return;

    auto Move = [&](PhysicsBody& Body, const CFrame& Target) {
        SetBodyPose(Body.rigidBody, Target);

        // bullet derives kinematic velocity from last-pose -> new-pose. after a
        // long park dat's a huge fake velocity dat would punch whatever touches it
        if (Snap) Body.rigidBody->setInterpolationWorldTransform(Body.rigidBody->getWorldTransform());
    };

    if (m_isServer) {
        // da server never writes remote parts, da part IS da latest owner pose
        for (uint32_t Id : m_remoteBodies) {
            auto BIt = m_bodies.find(Id);
            auto PIt = TrackedParts.find(Id);
            if (BIt == m_bodies.end() || !BIt->second.rigidBody || PIt == TrackedParts.end()) continue;
            Move(BIt->second, PIt->second->GetCFrame());
        }
        return;
    }

    // waking up after an idle stretch: bodies were parked wherever dey were when
    // stepping stopped, but da PARTS kept being presented. pull every body to its part
    if (Snap) {
        for (uint32_t Id : m_remoteBodies) {
            auto BIt = m_bodies.find(Id);
            auto PIt = TrackedParts.find(Id);
            if (BIt == m_bodies.end() || !BIt->second.rigidBody || PIt == TrackedParts.end()) continue;
            Move(BIt->second, PIt->second->GetCFrame());
        }
    }

    // client: only parts still mid-interpolation move. settled ones already sit
    // at der final pose, and dere can be thousands of dem
    double RenderT = NowSec() - kInterpDelaySec;
    for (uint32_t Id : m_activeTracks) {
        auto BIt = m_bodies.find(Id);
        auto TIt = m_netTracks.find(Id);
        if (BIt == m_bodies.end() || !BIt->second.remote || !BIt->second.rigidBody) continue;
        if (TIt == m_netTracks.end()) continue;

        CFrame Target;
        if (SampleTrack(TIt->second, RenderT, Target)) Move(BIt->second, Target);
    }
}

// once a frame, NOT per substep. at 144fps most frames run zero substeps, and
// a part only moving when physics happens to tick = visible stutter.
// walks da ACTIVE set only: a track leaves it once da render time passes its
// newest sample (final pose written), and comes back wif da next packet
void PhysicsWorld::PresentRemote(const std::unordered_map<uint32_t, BasePart*>& TrackedParts, bool MoveBodies) {
    if (!m_initialized || m_isServer) return;

    double RenderT = NowSec() - kInterpDelaySec;

    for (auto It = m_activeTracks.begin(); It != m_activeTracks.end();) {
        uint32_t Id = *It;

        auto BIt = m_bodies.find(Id);
        auto PIt = TrackedParts.find(Id);
        auto TIt = m_netTracks.find(Id);
        if (BIt == m_bodies.end() || !BIt->second.remote || !BIt->second.rigidBody ||
            PIt == TrackedParts.end() || TIt == m_netTracks.end() || TIt->second.Samples.empty()) {
            It = m_activeTracks.erase(It);
            continue;
        }

        CFrame Pose;
        SampleTrack(TIt->second, RenderT, Pose);

        if (MoveBodies) SetBodyPose(BIt->second.rigidBody, Pose);
        PIt->second->SetCFrameSilent(Pose); // silent, nothing to replicate from a render pose

        // render time caught up wif da newest sample: dat was da final write
        if (RenderT >= TIt->second.Samples.back().Time) It = m_activeTracks.erase(It);
        else ++It;
    }

    if (!m_absorbed.empty()) UpdateAbsorbed(TrackedParts, true);
}

void PhysicsWorld::UpdateAbsorbed(const std::unordered_map<uint32_t, BasePart*>& TrackedParts, bool OnlyRemoteRoots) {
    for (auto& [Id, Info] : m_absorbed) {
        auto RootIt = m_bodies.find(Info.rootNetId);
        if (RootIt == m_bodies.end() || !RootIt->second.rigidBody) continue;
        if (OnlyRemoteRoots && !RootIt->second.remote) continue;

        auto PIt = TrackedParts.find(Id);
        if (PIt == TrackedParts.end()) continue;

        // derived pose, every process computes it by itself, so nothing replicates
        PIt->second->SetCFrameSilent(BodyPose(RootIt->second) * Info.localOffset);
    }
}

void PhysicsWorld::FlushToDataModel(const std::unordered_map<uint32_t, BasePart*>& LocalParts,
                                    const std::unordered_map<uint32_t, BasePart*>& AllParts) {
    if (!m_initialized) return;

    for (auto& [Id, Part] : LocalParts) {
        if (Part->GetAnchored()) continue;
        if (m_absorbed.find(Id) != m_absorbed.end()) continue;

        auto It = m_bodies.find(Id);
        if (It == m_bodies.end() || !It->second.rigidBody) continue;

        PhysicsBody& Body = It->second;
        if (Body.remote) continue; // PresentRemote's job

        // write only what actually changed. resting bodies used to spam
        // CFrame/Velocity every step -> dirty set -> 20Hz packets of nothing.
        // synced* only moves when da part is written, so part == synced always
        // holds and UpdateBodyFromPart never reads our own write as a teleport
        CFrame Pose = BodyPose(Body);
        if (!SamePose(Body.syncedCf, Pose, kFlushEpsilon)) {
            Part->SetCFrame(Pose);
            Body.syncedCf = Pose;
        }

        Vector3 Vel = FromBt(Body.rigidBody->getLinearVelocity());
        if ((Vel - Body.syncedVel).Magnitude() > kVelEpsilon) {
            Part->SetVelocity(Vel);
            Body.syncedVel = Vel;
        }

        Vector3 RotVel = FromBt(Body.rigidBody->getAngularVelocity());
        if ((RotVel - Body.syncedRotVel).Magnitude() > kVelEpsilon) {
            Part->SetRotVelocity(RotVel);
            Body.syncedRotVel = RotVel;
        }
    }

    if (!m_absorbed.empty()) UpdateAbsorbed(AllParts, false);
}
