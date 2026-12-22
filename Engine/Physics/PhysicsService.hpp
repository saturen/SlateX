/*
    SlateX - 2026
*/
#pragma once
#include "../FemkaDM/Instance.hpp"
#include "../../Network/Shared/Signal.hpp"
#include "PhysicsWorld.hpp"
#include <unordered_map>
#include <unordered_set>
#include <vector>

class BasePart;
class WeldConstraint;
class NoCollisionConstraint;
class Humanoid;
class Player;

// per-phase cost of da last Tick, shown in da debug overlay (Shift+F2)
// (Collect = keeping da tracked set up to date, it no longer walks da tree)
struct PhysicsTimings {
    double CollectMs = 0, AssemblyMs = 0, SyncMs = 0, StepMs = 0;
    double FlushMs = 0, EventsMs = 0, PresentMs = 0, TotalMs = 0;
    int    Steps = 0;
};

struct PartInfo {
    bool Valid    = false;
    bool Remote   = false; // someone else simulates it
    bool Anchored = false;
};

// PERSISTENT. Used to be rebuilt from scratch every frame (GetDescendants + 4
// dynamic_casts per object = 15ms on 4000 parts in debug). Now it's kept up to
// date from da RenderableRegistry change log, so a frame where nothing changed
// costs nothing here
struct PhysicsTracked {
    std::unordered_map<Instance*, InstanceRef> Keep;  // keeps tracked parts alive
    std::unordered_map<uint32_t, BasePart*>    Parts; // phys id -> part
    std::unordered_map<BasePart*, uint32_t>    IdOf;
    std::unordered_map<uint32_t, PartInfo>     Info;
    std::vector<BasePart*>                     Pending; // server parts still waiting for a NetId

    // parts we simulate (or anchored ones): da only ones dat need a re-sync on
    // every substep. remote ones just follow net samples
    std::unordered_map<uint32_t, BasePart*> LocalParts;
    std::unordered_set<uint32_t>            RemoteIds;
    int LocalDynamic = 0; // non-anchored parts WE simulate. 0 = nothing to step

    // welds / nocollisions / humanoids: few, so just rebuilt from da registry lists
    std::vector<InstanceRef>                              SmallKeep;
    std::unordered_map<uint32_t, WeldConstraint*>         Welds;
    std::unordered_map<uint32_t, NoCollisionConstraint*>  NoCollisions;
    std::unordered_map<uint32_t, Humanoid*>               Humanoids;
    std::unordered_set<uint32_t>                          CharacterRoots; // humanoid roots WE simulate

    std::vector<uint32_t> NewIds; // need a body build before da next step
};

class PhysicsService : public Instance {
public:
    PhysicsService();
    ~PhysicsService() override;

    Signal Heartbeat;

    void Run();
    void Pause();
    bool IsRunning() const { return m_running; }

    bool IsServer() const;
    bool IsClient() const;

    float GetGravity() const { return m_world.GetGravity(); }
    void  SetGravity(float v) { m_world.SetGravity(v); NotifyChanged("Gravity"); }

    void Tick(float RealDt);

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "PhysicsService") return true;
        return Instance::IsA(ClassName);
    }

    PhysicsWorld& GetWorld() { return m_world; }
    const PhysicsTimings& GetTimings() const { return m_timings; }

private:
    // --- tracking (PhysicsService.cpp) ---
    void ProcessLog(bool AmServer, Player* LocalPlayerPtr);
    void AddPart(BasePart* Part, const InstanceRef& Ref, bool AmServer, Player* LocalPlayerPtr);
    void TrackPart(BasePart* Part, bool AmServer, Player* LocalPlayerPtr);
    void UntrackPart(BasePart* Part);
    void Classify(BasePart* Part, uint32_t Id, bool AmServer, Player* LocalPlayerPtr);
    void RetryPending(bool AmServer, Player* LocalPlayerPtr);
    void RefreshSmallTypes(bool AmServer, Player* LocalPlayerPtr);
    void RefreshSlice(bool AmServer, Player* LocalPlayerPtr);
    void KillFallenParts();
    void SyncAssemblies(float RealDt);

    // --- stepping ---
    void StepOnce(float FixedDt, bool AmServer, Player* LocalPlayerPtr, bool FirstStep, bool Idle);
    void DriveHumanoid(Humanoid* Hum, float FixedDt, bool AmServer, Player* LocalPlayerPtr);
    void FireTouched();

    PhysicsWorld   m_world;
    PhysicsTracked m_t;
    PhysicsTimings m_frame;   // being filled dis Tick
    PhysicsTimings m_timings; // last finished Tick

    bool   m_running     = false;
    float  m_accumulator = 0.f;
    std::unordered_set<uint64_t> m_touchingPairs;

    bool   m_booted        = false;
    bool   m_worldIdle     = false;
    bool   m_assemblyDirty = true;
    size_t m_sliceCursor   = 0;
    size_t m_smallCount    = 0;
    uint64_t m_weldSig     = 0;

    float m_smallTimer    = 1.f; // starts "due" so da first tick refreshes
    float m_pendingTimer  = 0.f;
    float m_pruneTimer    = 0.f;
    float m_killTimer     = 0.f;
    float m_assemblyTimer = 0.f;
    float m_logTimer      = 0.f;

    static constexpr float kSmallRefreshInterval = 0.25f;
    static constexpr float kPendingInterval      = 0.5f;
    static constexpr float kPruneInterval        = 2.f;
    static constexpr float kKillInterval         = 0.25f;
    static constexpr float kAssemblySyncInterval = 0.25f;
};
