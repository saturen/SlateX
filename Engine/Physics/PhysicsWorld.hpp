/*
    SlateX - 2026
*/
#pragma once
#include "PhysicsTypes.hpp"
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#ifdef _WIN32
#define ENGINE_API __declspec(dllexport)
#else
#define ENGINE_API
#endif

class BasePart;
class WeldConstraint;
class NoCollisionConstraint;
class Humanoid;

// File layout:
//   PhysicsWorld.cpp       lifecycle, step, rays, touching pairs, collision exclusion
//   PhysicsBodies.cpp      single body build/update/destroy
//   PhysicsAssemblies.cpp  weld clusters -> compound bodies
//   PhysicsRemote.cpp      remote (not ours) bodies, net samples, interpolation, flush
//   PhysicsCharacter.cpp   capsule + force based humanoid controller
//
// All maps are keyed by PHYS id: da NetId, or a local id for client-only parts
// (BasePart::GetPhysId). dat's da fix for da old 0xFFFFFFFF key collision
class ENGINE_API PhysicsWorld {
public:
    PhysicsWorld();
    ~PhysicsWorld();

    void Init(float gravity = -196.2f);
    void Shutdown();

    bool Step(float dt);

    void  SetGravity(float g);
    float GetGravity() const { return m_gravity; }
    bool  IsInitialized() const { return m_initialized; }

    // frees destroyed bodies. Step() does it already, dis is for da idle path
    // where nothing steps (safe: no manifold gets read, removal already cleaned dem)
    void FlushRetired() { FlushRetiredBodies(); }

    struct Stats { int Total = 0, Active = 0, Remote = 0, Anchored = 0; };
    Stats GetStats() const;

    // server doesnt interpolate anyting (nobody renders), clients do
    void SetServerRole(bool IsServer) { m_isServer = IsServer; }

    // --- bodies ---
    // Remote = someone else simulates dis part, we only follow it
    void SyncPart(BasePart* Part, bool Remote);
    void RemovePart(BasePart* Part);
    void PruneMissing(const std::unordered_map<uint32_t, BasePart*>& StillTracked);

    void SyncWeldedAssemblies(const std::unordered_map<uint32_t, BasePart*>& TrackedParts,
                              const std::unordered_map<uint32_t, WeldConstraint*>& TrackedWelds,
                              const std::unordered_set<uint32_t>& CharacterRootIds,
                              const std::unordered_set<uint32_t>& RemoteIds,
                              // only dese ids need a build check (no-weld fast path). null = check everyting
                              const std::vector<uint32_t>* OnlyIds = nullptr);

    bool HasCompounds() const { return !m_absorbed.empty(); }

    void SyncNoCollisions(const std::unordered_map<uint32_t, WeldConstraint*>& TrackedWelds,
                          const std::unordered_map<uint32_t, NoCollisionConstraint*>& TrackedNoCollisions);

    // --- remote bodies ---
    // da replicator calls dis when a CFrame arrives off da wire. returns true if da
    // world now owns da visual pose of dat part (caller should NOT leave da raw
    // network value sitting in da part)
    bool PushNetworkPose(uint32_t PhysId, const CFrame& Pose);

    void SetBodyRemote(uint32_t PhysId, bool Remote);
    void TeleportRemoteBody(uint32_t PhysId, const CFrame& NewCFrame);

    // once per substep, moves kinematic bodies so contacts see da right pose
    // Snap = also reset da kinematic velocity, for when bodies were parked at
    // stale poses (idle) and da world is about to run again
    void DriveRemoteBodies(const std::unordered_map<uint32_t, BasePart*>& TrackedParts, bool Snap = false);

    // once per FRAME (not per substep), writes interpolated poses into da parts
    // MoveBodies=false when da world isnt stepping, nothing to collide with
    void PresentRemote(const std::unordered_map<uint32_t, BasePart*>& TrackedParts, bool MoveBodies = true);

    // once per substep, bullet -> parts for bodies we simulate
    // LocalParts = da parts we simulate. AllParts is only for da derived poses of
    // welded children, which may not be in LocalParts
    void FlushToDataModel(const std::unordered_map<uint32_t, BasePart*>& LocalParts,
                          const std::unordered_map<uint32_t, BasePart*>& AllParts);

    // --- queries ---
    float RaycastDown(const Vector3& Origin, float MaxDistance, uint32_t IgnoreId) const;
    bool  RaycastFloor(uint32_t RootId, const Vector3& Origin, float MaxDistance, FloorInfo& Out) const;
    void  GetTouchingPairs(std::vector<std::pair<uint32_t, uint32_t>>& Out) const;

    // --- character ---
    void ApplyCharacterForces(uint32_t RootId, Humanoid* Hum, float FixedDt);
    btCollisionShape* CreateCapsuleShape(BasePart* Part) const;
    float GetCapsuleHalfHeight(const PhysicsBody* Body) const;

private:
    // bodies
    PhysicsBody       BuildBody(BasePart* Root, const std::vector<BasePart*>& Absorbed,
                                bool IsCharacter, const BodySeed& Seed);
    void              UpdateBodyFromPart(BasePart* Part, PhysicsBody& Body);
    void              RebuildStandalone(BasePart* Part, PhysicsBody& Body);
    void              DestroyBody(PhysicsBody* Body);
    void              FlushRetiredBodies();
    btCollisionShape* CreateShape(BasePart* Part) const;

    // assemblies
    uint32_t ResolveRoot(uint32_t PartId, const std::unordered_map<uint32_t, uint32_t>& ParentOf) const;

    // remote
    void UpdateAbsorbed(const std::unordered_map<uint32_t, BasePart*>& TrackedParts, bool OnlyRemoteRoots);

    std::unique_ptr<btDefaultCollisionConfiguration>      m_collisionConfig;
    std::unique_ptr<btCollisionDispatcher>                m_dispatcher;
    std::unique_ptr<btBroadphaseInterface>                m_broadphase;
    std::unique_ptr<btSequentialImpulseConstraintSolver>  m_solver;
    std::unique_ptr<btDiscreteDynamicsWorld>              m_world;

    std::unordered_map<uint32_t, PhysicsBody>  m_bodies;
    std::unordered_map<uint32_t, AbsorbedInfo> m_absorbed;
    std::unordered_map<uint32_t, NetTrack>     m_netTracks;

    // all remote bodies (server drives dese from da part), and da ones whose
    // net track still has an unfinished interpolation (client presents only dese,
    // a part at rest costs nothing per frame)
    std::unordered_set<uint32_t> m_remoteBodies;
    std::unordered_set<uint32_t> m_activeTracks;

    std::unordered_map<uint32_t, std::vector<uint32_t>> m_clusterSignatures;
    std::unordered_map<uint32_t, bool>                  m_clusterWasCharacter;

    // compound child index -> part id, per root. child 0 = root's own shape
    std::unordered_map<uint32_t, std::unordered_map<int, uint32_t>> m_compoundChildMap;

    class PairFilter : public btOverlapFilterCallback {
    public:
        PhysicsWorld* owner = nullptr;
        bool needBroadphaseCollision(btBroadphaseProxy* proxy0, btBroadphaseProxy* proxy1) const override;
    };

    static uint64_t MakePairKey(uint32_t A, uint32_t B) {
        if (A > B) std::swap(A, B);
        return (static_cast<uint64_t>(A) << 32) | static_cast<uint64_t>(B);
    }

    std::unique_ptr<PairFilter>  m_pairFilter;
    std::unordered_set<uint64_t> m_excludedPairs;

    struct RetiredBody {
        btRigidBody*          Rb;
        btDefaultMotionState* Ms;
        btCollisionShape*     Shape;
    };
    std::vector<RetiredBody> m_retired;

    float m_gravity     = -196.2f;
    bool  m_initialized = false;
    bool  m_isServer    = false;
};
