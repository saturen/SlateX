/*
    SlateX - 2026
*/
#include "PhysicsService.hpp"
#include "../FemkaDM/DataModel.hpp"
#include "../FemkaDM/Workspace.hpp"
#include "../FemkaDM/BasePart.hpp"
#include "../FemkaDM/WeldConstraint.hpp"
#include "../FemkaDM/NoCollisionConstraint.hpp"
#include "../FemkaDM/Humanoid.hpp"
#include "../FemkaDM/BaseScript.hpp"
#include "../FemkaDM/Player.hpp"
#include "../FemkaDM/RenderableRegistry.hpp"
#include "../Reflection/Reflection.hpp"
#include "../Reflection/PropTraits.hpp"
#include "../Scripting/KakaScheduler.hpp"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <limits>

namespace {
    constexpr float kFixedDt         = 1.f / 60.f;
    constexpr int   kMaxStepsPerTick = 5;
    constexpr float kMaxAccumulator  = kFixedDt * kMaxStepsPerTick;

    // once a tick has eaten dis much, stop stepping and drop da backlog. da sim
    // slows down instead of da whole process (network poll, lua) starving
    constexpr double kTickBudgetMs   = 40.0;

    using Clock = std::chrono::steady_clock;

    // ms since Lap, and Lap moves to now
    double LapMs(Clock::time_point& Lap) {
        auto Now = Clock::now();
        double Ms = std::chrono::duration<double, std::milli>(Now - Lap).count();
        Lap = Now;
        return Ms;
    }

    // server: ownerless = server's. client: ownerless = SERVER's, ownership is
    // someting da server GRANTS. (claiming ownerless parts once made da client
    // simulate da whole fountain in parallel and fight its own replication)
    bool IsOwnedHere(BasePart* Part, bool AmServer, Player* LocalPlayerPtr) {
        auto Owner = Part->GetNetworkOwner();
        if (AmServer) return !Owner;
        if (Part->GetNetId() == 0) return true; // client-local part, server never heard of it
        return LocalPlayerPtr && Owner && Owner.get() == LocalPlayerPtr;
    }
}

PhysicsService::PhysicsService() : Instance("PhysicsService") {
    m_world.Init();
    RenderableRegistry::Get().EnableLog(true);
}

PhysicsService::~PhysicsService() {
    RenderableRegistry::Get().EnableLog(false);
    m_world.Shutdown();
}

void PhysicsService::Run() {
    m_running = true;
}

void PhysicsService::Pause() {
    m_running = false;
    m_accumulator = 0.f;
}

bool PhysicsService::IsServer() const { return BaseScript::IsProcessServer(); }
bool PhysicsService::IsClient() const { return !BaseScript::IsProcessServer(); }

// ============================== Tick ==============================

void PhysicsService::Tick(float RealDt) {
    if (!m_world.IsInitialized()) return;

    bool AmServer = IsServer();
    m_world.SetServerRole(AmServer);
    auto LocalPlayer = Player::GetLocalPlayer();
    Player* Local = LocalPlayer.get();

    auto TickStart = Clock::now();

    // always, even paused, so da registry log cant pile up
    ProcessLog(AmServer, Local);
    if (!m_running) return;

    m_frame = PhysicsTimings{};
    auto& Reg = RenderableRegistry::Get();

    // da few welds/humanoids/nocollisions: periodic, or sooner if a count moved
    size_t SmallNow = Reg.Of(RenderableType::Weld).size()
                    + Reg.Of(RenderableType::NoCollision).size()
                    + Reg.Of(RenderableType::Humanoid).size();
    m_smallTimer += RealDt;
    if (m_smallTimer >= kSmallRefreshInterval || SmallNow != m_smallCount) {
        m_smallTimer = 0.f;
        RefreshSmallTypes(AmServer, Local);
    }

    m_pendingTimer += RealDt;
    if (m_pendingTimer >= kPendingInterval) {
        m_pendingTimer = 0.f;
        if (!m_t.Pending.empty()) RetryPending(AmServer, Local);
    }

    auto Lap = TickStart;
    m_frame.CollectMs = LapMs(Lap);

    SyncAssemblies(RealDt);
    m_frame.AssemblyMs = LapMs(Lap);

    // a rotating window of parts gets re-checked each frame (ownership, anchored,
    // resize). never all of dem in one frame, dat was da old 15ms spike
    RefreshSlice(AmServer, Local);

    m_killTimer += RealDt;
    if (AmServer && m_killTimer >= kKillInterval) { m_killTimer = 0.f; KillFallenParts(); }

    // safety net for bodies whose part vanished wifout us hearing about it
    m_pruneTimer += RealDt;
    if (m_pruneTimer >= kPruneInterval) { m_pruneTimer = 0.f; m_world.PruneMissing(m_t.Parts); }
    m_frame.CollectMs += LapMs(Lap);

    m_accumulator += RealDt;
    if (m_accumulator > kMaxAccumulator) m_accumulator = kMaxAccumulator;

    // nothing here is simulated locally (client watching a server's parts, or a
    // server wif only anchored stuff) = dere is NOTHING for bullet to resolve.
    // skip step/flush/touched entirely, remote parts still get interpolated below
    const bool Idle = m_t.LocalDynamic <= 0;
    if (m_worldIdle && !Idle) m_world.DriveRemoteBodies(m_t.Parts, true); // waking up: snap da parked kinematics
    m_worldIdle = Idle;
    if (Idle) m_world.FlushRetired();

    int Steps = 0;
    while (m_accumulator >= kFixedDt && Steps < kMaxStepsPerTick) {
        StepOnce(kFixedDt, AmServer, Local, Steps == 0, Idle);
        m_accumulator -= kFixedDt;
        Steps++;

        double SpentMs = std::chrono::duration<double, std::milli>(Clock::now() - TickStart).count();
        if (SpentMs > kTickBudgetMs) { m_accumulator = 0.f; break; }
    }
    m_frame.Steps = Steps;

    // interpolated remote poses, once per frame no matter how many steps ran
    Lap = Clock::now();
    m_world.PresentRemote(m_t.Parts, !Idle);
    m_frame.PresentMs = LapMs(Lap);

    m_frame.TotalMs = std::chrono::duration<double, std::milli>(Clock::now() - TickStart).count();
    m_timings = m_frame;

    // every 2s: dat's da line to read when parts look frozen. a slow tick
    // = slow-mo sim (steps capped per tick), active=0 wif parts in da air
    // = bodies fell asleep, dynamic count dropping = parts got destroyed
    m_logTimer += RealDt;
    if (m_logTimer >= 2.f) {
        m_logTimer = 0.f;
        auto St = m_world.GetStats();
        std::cout << "[Physics " << (AmServer ? "server" : "client") << "] tick="
                  << m_timings.TotalMs << "ms (collect " << m_timings.CollectMs
                  << " asm " << m_timings.AssemblyMs << " sync " << m_timings.SyncMs
                  << " step " << m_timings.StepMs << " flush " << m_timings.FlushMs
                  << " events " << m_timings.EventsMs << " present " << m_timings.PresentMs
                  << ") steps=" << m_timings.Steps << " bodies=" << St.Total
                  << " active=" << St.Active << " remote=" << St.Remote
                  << " anchored=" << St.Anchored << (Idle ? " IDLE" : "") << "\n";
    }
}

// ============================== tracking ==============================

// da registry logs every part dat enters/leaves da workspace. we replay dat
// log instead of walking da whole tree each frame
void PhysicsService::ProcessLog(bool AmServer, Player* LocalPlayerPtr) {
    auto& Reg = RenderableRegistry::Get();

    // parts dat were already in da workspace before da log was switched on
    if (!m_booted) {
        m_booted = true;
        for (const auto& E : Reg.Of(RenderableType::Part)) {
            auto Ref = E.Obj->weak_from_this().lock();
            if (Ref) AddPart(static_cast<BasePart*>(E.Obj), Ref, AmServer, LocalPlayerPtr);
        }
    }

    if (Reg.Log().empty()) return;

    // moved out first: AddPart/UntrackPart can trigger more registry traffic
    std::vector<RenderableChange> Log = std::move(Reg.Log());
    Reg.Log().clear();

    for (auto& C : Log) {
        if (C.Type != RenderableType::Part) continue;
        auto* Part = static_cast<BasePart*>(C.Obj);

        if (C.Added) AddPart(Part, C.Ref, AmServer, LocalPlayerPtr);
        else         UntrackPart(Part);
    }
}

void PhysicsService::AddPart(BasePart* Part, const InstanceRef& Ref, bool AmServer, Player* LocalPlayerPtr) {
    if (!Part || !Ref) return;
    if (m_t.IdOf.find(Part) != m_t.IdOf.end()) return; // boot scan + log can both report it

    m_t.Keep[Part] = Ref;

    // server-only parts (FilterMode::Server) never get a NetId and were never
    // simulated server side, keeping it dat way. a part dat's just waiting for
    // its NetId gets picked up by RetryPending
    if (Part->GetNetId() == 0 && AmServer) {
        if (std::find(m_t.Pending.begin(), m_t.Pending.end(), Part) == m_t.Pending.end())
            m_t.Pending.push_back(Part);
        return;
    }
    TrackPart(Part, AmServer, LocalPlayerPtr);
}

void PhysicsService::TrackPart(BasePart* Part, bool AmServer, Player* LocalPlayerPtr) {
    // client-local parts get a local phys id, so dey no longer all collapse
    // onto one 0xFFFFFFFF key
    uint32_t Id = Part->GetPhysId();

    m_t.Parts[Id]   = Part;
    m_t.IdOf[Part]  = Id;
    Classify(Part, Id, AmServer, LocalPlayerPtr);
    m_t.NewIds.push_back(Id);
}

void PhysicsService::UntrackPart(BasePart* Part) {
    auto IdIt = m_t.IdOf.find(Part);
    if (IdIt == m_t.IdOf.end()) {
        auto PIt = std::find(m_t.Pending.begin(), m_t.Pending.end(), Part);
        if (PIt != m_t.Pending.end()) m_t.Pending.erase(PIt);
        m_t.Keep.erase(Part);
        return;
    }

    uint32_t Id = IdIt->second;

    // Keep still holds it, so da part is alive for dis call
    m_world.RemovePart(Part);

    auto InfoIt = m_t.Info.find(Id);
    if (InfoIt != m_t.Info.end()) {
        if (InfoIt->second.Valid) {
            if (InfoIt->second.Remote) m_t.RemoteIds.erase(Id);
            else {
                m_t.LocalParts.erase(Id);
                if (!InfoIt->second.Anchored) m_t.LocalDynamic--;
            }
        }
        m_t.Info.erase(InfoIt);
    }

    m_t.Parts.erase(Id);
    m_t.IdOf.erase(IdIt);
    m_t.Keep.erase(Part); // last, dis may free da part
}

// who simulates dis part right now. keeps RemoteIds / LocalParts / LocalDynamic
// consistent so nobody has to scan to find out
void PhysicsService::Classify(BasePart* Part, uint32_t Id, bool AmServer, Player* LocalPlayerPtr) {
    bool Anchored = Part->GetAnchored();
    bool Remote   = !Anchored && !IsOwnedHere(Part, AmServer, LocalPlayerPtr);

    PartInfo& I = m_t.Info[Id];
    if (I.Valid) {
        if (I.Remote == Remote && I.Anchored == Anchored) return;

        if (I.Remote) m_t.RemoteIds.erase(Id);
        else {
            m_t.LocalParts.erase(Id);
            if (!I.Anchored) m_t.LocalDynamic--;
        }
    }

    I.Valid    = true;
    I.Remote   = Remote;
    I.Anchored = Anchored;

    if (Remote) m_t.RemoteIds.insert(Id);
    else {
        m_t.LocalParts[Id] = Part;
        if (!Anchored) m_t.LocalDynamic++;
    }
}

void PhysicsService::RetryPending(bool AmServer, Player* LocalPlayerPtr) {
    for (size_t i = 0; i < m_t.Pending.size();) {
        BasePart* Part = m_t.Pending[i];
        if (Part->GetNetId() == 0) { ++i; continue; }

        m_t.Pending[i] = m_t.Pending.back();
        m_t.Pending.pop_back();
        TrackPart(Part, AmServer, LocalPlayerPtr);
    }
}

void PhysicsService::RefreshSmallTypes(bool AmServer, Player* LocalPlayerPtr) {
    auto& Reg = RenderableRegistry::Get();
    auto& T = m_t;

    T.SmallKeep.clear();
    T.Welds.clear();
    T.NoCollisions.clear();
    T.Humanoids.clear();

    uint64_t Sig = 0;

    for (const auto& E : Reg.Of(RenderableType::Weld)) {
        auto Ref = E.Obj->weak_from_this().lock();
        if (!Ref) continue;
        T.SmallKeep.push_back(Ref);

        auto* Weld = static_cast<WeldConstraint*>(E.Obj);
        if (Weld->GetNetId() == 0) continue;
        T.Welds[Weld->GetNetId()] = Weld;
        Sig += Weld->GetNetId() * 101ull + (Weld->GetEnabled() ? 7ull : 0ull);
    }
    for (const auto& E : Reg.Of(RenderableType::NoCollision)) {
        auto Ref = E.Obj->weak_from_this().lock();
        if (!Ref) continue;
        T.SmallKeep.push_back(Ref);

        auto* Nc = static_cast<NoCollisionConstraint*>(E.Obj);
        if (Nc->GetNetId() != 0) T.NoCollisions[Nc->GetNetId()] = Nc;
    }
    for (const auto& E : Reg.Of(RenderableType::Humanoid)) {
        auto Ref = E.Obj->weak_from_this().lock();
        if (!Ref) continue;
        T.SmallKeep.push_back(Ref);

        auto* Hum = static_cast<Humanoid*>(E.Obj);
        if (Hum->GetNetId() != 0) T.Humanoids[Hum->GetNetId()] = Hum;
    }

    m_smallCount = Reg.Of(RenderableType::Weld).size()
                 + Reg.Of(RenderableType::NoCollision).size()
                 + Reg.Of(RenderableType::Humanoid).size();

    if (Sig != m_weldSig) {
        m_weldSig = Sig;
        m_assemblyDirty = true;
    }

    m_world.SyncNoCollisions(T.Welds, T.NoCollisions);

    // humanoid roots WE simulate. dose become capsules
    std::unordered_set<uint32_t> NewRoots;
    for (auto& [HumId, Hum] : T.Humanoids) {
        auto RootPart = std::dynamic_pointer_cast<BasePart>(Hum->GetRootPart());
        if (!RootPart || RootPart->GetNetId() == 0) continue;
        if (!IsOwnedHere(RootPart.get(), AmServer, LocalPlayerPtr)) continue;
        NewRoots.insert(RootPart->GetPhysId());
    }

    // a root dat gained/lost "character" status needs its body rebuilt
    auto Rebuild = [&](uint32_t Id) {
        auto PIt = T.Parts.find(Id);
        if (PIt == T.Parts.end()) return;
        Classify(PIt->second, Id, AmServer, LocalPlayerPtr); // ownership may have just flipped too
        T.NewIds.push_back(Id);
    };
    for (uint32_t Id : NewRoots)         if (T.CharacterRoots.find(Id) == T.CharacterRoots.end()) Rebuild(Id);
    for (uint32_t Id : T.CharacterRoots) if (NewRoots.find(Id) == NewRoots.end())                  Rebuild(Id);
    T.CharacterRoots = std::move(NewRoots);
}

// re-checks a slice of da parts per frame. covers everyting dat changes wifout
// a registry event: NetworkOwner flips, Anchored, resizes. da flat registry list
// is da iteration order, so dere's no scan over maps
void PhysicsService::RefreshSlice(bool AmServer, Player* LocalPlayerPtr) {
    const auto& List = RenderableRegistry::Get().Of(RenderableType::Part);
    size_t N = List.size();
    if (N == 0) return;

    size_t Count = std::max<size_t>(32, N / 16);
    if (Count > N) Count = N;

    for (size_t i = 0; i < Count; i++) {
        if (m_sliceCursor >= N) m_sliceCursor = 0;
        auto* Part = static_cast<BasePart*>(List[m_sliceCursor++].Obj);

        auto IdIt = m_t.IdOf.find(Part);
        if (IdIt == m_t.IdOf.end()) continue;
        uint32_t Id = IdIt->second;

        Classify(Part, Id, AmServer, LocalPlayerPtr);

        // local parts get synced every step anyway, remote ones only here
        auto InfoIt = m_t.Info.find(Id);
        if (InfoIt != m_t.Info.end() && InfoIt->second.Remote)
            m_world.SyncPart(Part, true);
    }
}

void PhysicsService::KillFallenParts() {
    auto Ws = DataModel::GetWorkspace();
    if (!Ws || !Ws->GetFallHeightEnabled()) return;

    float KillY = Ws->GetFallenPartsDestroyHeight();

    std::vector<BasePart*> Doomed;
    for (auto& [Id, Part] : m_t.Parts)
        if (Part->GetPosition().Y < KillY) Doomed.push_back(Part);

    for (BasePart* Part : Doomed) {
        auto Parent = Part->GetParent();
        if (Parent && Parent->IsA("Model")) {
            if (auto HumInst = Parent->FindFirstChildOfClass("Humanoid"))
                std::static_pointer_cast<Humanoid>(HumInst)->TakeDamage(std::numeric_limits<float>::max());
        }
        Part->Destroy();
    }
}

// builds bodies for new parts and re-does welded assemblies, but ONLY when
// something told us to. no welds = every part is its own body, so just da new
// ones need a look. wif welds around we fall back to da full pass
void PhysicsService::SyncAssemblies(float RealDt) {
    auto& T = m_t;
    m_assemblyTimer += RealDt;

    bool WeldMode = !T.Welds.empty() || m_world.HasCompounds();

    if (WeldMode) {
        bool Due = !T.NewIds.empty() || m_assemblyDirty || m_assemblyTimer >= kAssemblySyncInterval;
        if (!Due) return;
        m_world.SyncWeldedAssemblies(T.Parts, T.Welds, T.CharacterRoots, T.RemoteIds, nullptr);
    } else {
        if (T.NewIds.empty()) return;
        m_world.SyncWeldedAssemblies(T.Parts, T.Welds, T.CharacterRoots, T.RemoteIds, &T.NewIds);
    }

    T.NewIds.clear();
    m_assemblyDirty = false;
    m_assemblyTimer = 0.f;
}

// ============================== stepping ==============================

void PhysicsService::DriveHumanoid(Humanoid* Hum, float FixedDt, bool AmServer, Player* LocalPlayerPtr) {
    auto RootPart = std::dynamic_pointer_cast<BasePart>(Hum->GetRootPart());
    if (!RootPart || RootPart->GetNetId() == 0) return;
    if (!IsOwnedHere(RootPart.get(), AmServer, LocalPlayerPtr)) return;

    Hum->EvaluateStateMachine(FixedDt);
    if (!Hum->StateRunsMotor()) return; // Kinematic/Knocked/GettingUp/Climbing: no capsule motor yet

    Hum->StepTurn(FixedDt);
    m_world.ApplyCharacterForces(RootPart->GetPhysId(), Hum, FixedDt);
}

void PhysicsService::StepOnce(float FixedDt, bool AmServer, Player* LocalPlayerPtr, bool FirstStep, bool Idle) {
    auto& T = m_t;
    auto Lap = Clock::now();

    // 1. forces on character capsules
    for (auto& [Id, Hum] : T.Humanoids)
        DriveHumanoid(Hum, FixedDt, AmServer, LocalPlayerPtr);

    // 2. part -> body sync, for da parts WE simulate (and anchored ones). remote
    //    parts got dere bodies when dey were added and are re-checked in slices
    for (auto& [Id, Part] : T.LocalParts)
        m_world.SyncPart(Part, false);

    // 3. kinematic bodies jump to dis frame's pose (same pose for every
    //    substep of a frame, so once is enough)
    if (FirstStep && !Idle) m_world.DriveRemoteBodies(T.Parts);
    m_frame.SyncMs += LapMs(Lap);

    if (!Idle) {
        // 4. integrate
        m_world.Step(FixedDt);
        m_frame.StepMs += LapMs(Lap);

        // 5. bullet -> parts. only da ones we simulate, remote ones are
        //    presented once per frame instead
        m_world.FlushToDataModel(T.LocalParts, T.Parts);
        m_frame.FlushMs += LapMs(Lap);

        // 6. Touched
        FireTouched();
    }

    // 7. Heartbeat
    lua_State* L = KakaScheduler::Get().GetLua().lua_state();
    Heartbeat.Fire({ sol::make_object(L, FixedDt) });
    m_frame.EventsMs += LapMs(Lap);
}

void PhysicsService::FireTouched() {
    std::vector<std::pair<uint32_t, uint32_t>> Pairs;
    m_world.GetTouchingPairs(Pairs);

    std::unordered_set<uint64_t> Current;
    Current.reserve(Pairs.size());
    lua_State* L = KakaScheduler::Get().GetLua().lua_state();

    for (auto& [A, B] : Pairs) {
        uint32_t Lo = A < B ? A : B;
        uint32_t Hi = A < B ? B : A;
        uint64_t Key = (static_cast<uint64_t>(Lo) << 32) | static_cast<uint64_t>(Hi);
        Current.insert(Key);

        if (m_touchingPairs.find(Key) != m_touchingPairs.end()) continue;

        auto AIt = m_t.Parts.find(Lo);
        auto BIt = m_t.Parts.find(Hi);
        if (AIt == m_t.Parts.end() || BIt == m_t.Parts.end()) continue;

        BasePart* PartA = AIt->second;
        BasePart* PartB = BIt->second;

        // nobody listening = dont even build da lua args. on a pile of cubes
        // dis was da whole events cost
        if (!PartA->Touched.HasListeners() && !PartB->Touched.HasListeners()) continue;

        PartA->Touched.Fire({ ClassRegistry::Get().Push(PartB->shared_from_this(), L) });
        PartB->Touched.Fire({ ClassRegistry::Get().Push(PartA->shared_from_this(), L) });
    }

    m_touchingPairs = std::move(Current);
}

// Lua registration lives HERE on purpose. a separate cpp wif only a static
// initializer gets dropped by da linker (static lib), and Run() goes nil
namespace {
    bool RegisterPhysicsServiceClass = [] {
        ClassDescriptor Desc;
        Desc.className     = "PhysicsService";
        Desc.baseClassName = "Instance";
        Desc.members.push_back(
            MakeProperty<PhysicsService>("Gravity", &PhysicsService::GetGravity, &PhysicsService::SetGravity));
        Desc.luaCreatable = false;   // lua-only restriction, C++ factory stays
        ClassRegistry::Get().Register(std::move(Desc));

        ClassRegistry::Get().RegisterFactory("PhysicsService",
            [] { return std::make_shared<PhysicsService>(); });

        ClassRegistry::Get().RegisterPush("PhysicsService",
            [](InstanceRef ref, sol::state_view L) -> sol::object {
                return sol::make_object(L, std::static_pointer_cast<PhysicsService>(ref));
            });

        ClassRegistry::Get().RegisterBindLua("PhysicsService",
            [](sol::state& Lua) {
                Lua.new_usertype<PhysicsService>("PhysicsService",
                    sol::no_constructor,
                    sol::base_classes, sol::bases<Instance>(),

                    sol::meta_function::index,     InstanceIndex,
                    sol::meta_function::new_index, InstanceNewIndex,

                    "Heartbeat", sol::property([](PhysicsService& self) -> Signal& { return self.Heartbeat; }),

                    "Run",       &PhysicsService::Run,
                    "Pause",     &PhysicsService::Pause,
                    "IsRunning", &PhysicsService::IsRunning,
                    "IsServer",  &PhysicsService::IsServer,
                    "IsClient",  &PhysicsService::IsClient
                );
            });

        return true;
    }();
}