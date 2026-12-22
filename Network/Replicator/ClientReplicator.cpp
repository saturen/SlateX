/*
    SlateX - 2026
*/
#include "ClientReplicator.hpp"
#include "../Shared/NetworkEvent.hpp"
#include "../Shared/LuaArgSerializer.hpp"
#include "../Shared/Players.hpp"
#include "../../Engine/Scripting/KakaScheduler.hpp"
#include "../../Engine/FemkaDM/DataModel.hpp"
#include "../../Engine/FemkaDM/LocalScript.hpp"
#include "../../Engine/FemkaDM/BasePart.hpp"
#include "../../Engine/Physics/PhysicsService.hpp"
#include "../../Engine/Reflection/Reflection.hpp"
#include "../../Engine/Reflection/PropTraits.hpp"
#include "../../Engine/slDBG/slDBG.hpp"

#include <iostream>
#include <sstream>

ClientReplicator* ClientReplicator::s_active = nullptr;

ClientReplicator::ClientReplicator(std::unique_ptr<ITransport> Transport)
    : ReplicatorBase(std::move(Transport)) {
    m_log = slDBG::NewLog("Logs/ClientReplicator.log", "ClientReplicator");
}

bool ClientReplicator::Connect(const std::string& Host, uint16_t Port) {
    if (m_log) m_log->Info("Connecting to", Host + ":" + std::to_string(Port));
    bool Ok = m_transport->Connect(Host, Port);
    if (Ok) s_active = this;
    return Ok;
}

InstanceRef ClientReplicator::ApplyInstanceAdded(uint32_t NetId, uint32_t ParentNetId,
                                                   const std::string& ClassName, const std::string& Name) {
    std::ostringstream Detail;
    Detail << "NetId=" << NetId
        << " ParentNetId=" << ParentNetId
        << " ClassName=" << ClassName
        << " Name=" << Name;
    if (m_log) m_log->Info("entry", Detail.str());

    InstanceRef Parent = ParentNetId == 0 ? DataModel::Get() : Instance::FindByNetId(ParentNetId);
    if (!Parent) {
        std::ostringstream Detail;
        Detail << "Unknwon parent id: " << ParentNetId;
        if (m_log) m_log->Err("dropped!", Detail.str());
        return nullptr;
    }

    InstanceRef Result;

    // already known on this side — a reparent re-fires InstanceAdded for da
    // same NetId (see WatchAndMaybeBroadcast on da server), just move it,
    // dont spawn a duplicate sitting under da new parent too
    if (auto Existing = Instance::FindByNetId(NetId)) {
        std::ostringstream Detail;
        Detail << "reparenting: " << Parent->GetName() << std::endl;
        if (m_log) m_log->Info("entry", Detail.str());

        Existing->SetParent(Parent);
        Result = Existing;
    }
    // top-level under game might already be one of da default services
    // CreateDefaultServices made locally on this side too — match by name,
    // dont spawn a duplicate, just give da existing one da right NetId
    else if (ParentNetId == 0 && Parent->FindFirstChild(Name)) {
        Result = Parent->FindFirstChild(Name);
        Result->SetNetId(NetId);
    }
    else {
        auto Inst = ClassRegistry::Get().Create(ClassName);
        if (!Inst) {
            std::ostringstream Detail;
            Detail << "unknown class!! " << ClassName;
            if (m_log) m_log->Err("dropped!", Detail.str());
            return nullptr;
        }

        Inst->SetName(Name);
        Inst->SetNetId(NetId);
        Inst->SetParent(Parent);
        
        Result = Inst;

        if (ClassName == "Player") {
            auto PlayersService = std::dynamic_pointer_cast<Players>(DataModel::Get()->FindFirstChild("Players"));
            if (PlayersService) {
                lua_State* L = KakaScheduler::Get().GetLua().lua_state();
                sol::object PlayerObj = ClassRegistry::Get().Push(Result, L);
                PlayersService->PlayerAdded.Fire({ PlayerObj });
            }
        }
    }

    Result->OnChanged = [this, Result](const std::string& PropName) {
        if (m_applyingRemote) return; // change came FROM da network, dont echo it back

        if (PropName != "CFrame" && PropName != "Position") return;
        if (!m_ownedNetIds.count(Result->GetNetId())) return;

        auto Part = std::dynamic_pointer_cast<BasePart>(Result);
        if (!Part) return;

        Serializer S;
        S.WriteUInt32(Result->GetNetId());
        S.WriteString(PropTraits<CFrame>::Serialize(Part->GetCFrame()));
        m_transport->Send(PacketSignal::OwnerCFrameUpdate, S);
    };

    return Result;
}

void ClientReplicator::ApplyProperty(InstanceRef Inst, const std::string& PropName, sol::object Value) {
    if (!Inst) return;

    // marks dis change as "came from da network" — da owner-update hook
    // in ApplyInstanceAdded checks dis flag and refuses to fire while
    struct Guard {
        bool& Flag;
        explicit Guard(bool& F) : Flag(F) { Flag = true; }
        ~Guard() { Flag = false; }
    } G(m_applyingRemote);

    if (PropName == "Name") {
        if (Value.is<std::string>()) Inst->SetName(Value.as<std::string>());
        return;
    }

    // locally-owned parts: skip CFrame echoes of our OWN OwnerCFrameUpdate
    // traffic coming back at 20Hz — applying a 50ms-stale pose over locally
    // simulated state reads as an external teleport to UpdateBodyFromPart
    // (snap + zero velocity = permanent stutter on everyting you own). if a
    // hard server-side setback on an owned part is ever needed, dat deserves
    // an explicit forced-sync signal, not reuse of da echo path
    if ((PropName == "CFrame" || PropName == "Position") &&
        m_ownedNetIds.count(Inst->GetNetId()))
        return;

    std::string ClassName = Inst->GetClassName();
    const PropertyDescriptor* Prop = nullptr;
    while (!ClassName.empty()) {
        const ClassDescriptor* Desc = ClassRegistry::Get().Find(ClassName);
        if (!Desc) break;
        Prop = Desc->FindProp(PropName);
        if (Prop) break;
        ClassName = Desc->baseClassName;
    }

    // network poses are NOT written straight into da part anymore. dey go to
    // da physics world as an interpolation sample, and da part keeps showing
    // da interpolated pose. writing raw server poses here + interpolating in
    // physics = da part flips between two sources = da teleport epilepsy
    auto Part = std::dynamic_pointer_cast<BasePart>(Inst);
    bool IsPose = Part && (PropName == "CFrame" || PropName == "Position");
    CFrame Prev = IsPose ? Part->GetCFrame() : CFrame::Identity();

    if (Prop && Prop->setLua) Prop->setLua(Inst.get(), Value);

    if (IsPose) {
        auto Physics = DataModel::GetPhysicsService();
        if (Physics && Physics->GetWorld().PushNetworkPose(Part->GetPhysId(), Part->GetCFrame()))
            Part->SetCFrameSilent(Prev);
    }
}

// reads ONE property value off da stream and applies it — including da
// InstanceRef tag-peek race handling. Value bytes are consumed in EVERY
// branch (unknown target, pending referenced NetId, or normal apply) or
// da rest of da packet stream misreads
void ClientReplicator::ApplyChangeValue(InstanceRef Inst, const std::string& PropName, Deserializer& D) {
    if (!Inst) {
        // unknown target — MUST still consume da value bytes
        LuaArgSerializer::DeserializeArg(D, KakaScheduler::Get().GetLua());
        return;
    }

    // peek da tag BEFORE letting DeserializeArg's generic "unknown
    // NetId -> nil" fallback swallow an InstanceRef dat just hasnt
    // shown up client-side YET (its own InstanceAdded packet simply
    // hasnt finished processing, maybe still queued in m_pendingAdds
    // itself) — same race ProcessInstanceEntry's own parent-retry
    // already covers, just for a property's VALUE instead of an
    // instance's PARENT
    size_t TagPos = D.GetOffset();
    uint8_t Tag = D.ReadByte();
    if (Tag == static_cast<uint8_t>(LuaArgTag::InstanceRef)) {
        uint32_t RefNetId = D.ReadUInt32();
        if (RefNetId != 0 && !Instance::FindByNetId(RefNetId)) {
            m_pendingPropertyChanges.push_back({ Inst->GetNetId(), PropName, RefNetId, std::chrono::steady_clock::now() });
            return;
        }
    }
    D.SetOffset(TagPos); // rewind — eider it wasnt an InstanceRef tag at all, or it resolved fine

    auto Value = LuaArgSerializer::DeserializeArg(D, KakaScheduler::Get().GetLua());
    ApplyProperty(Inst, PropName, Value);
}

// unified entry point — tries right now, queues instead of dropping if
// da parent just isnt resolved YET (see PendingInstanceAdd's comment in
// da header for why dis race exists at all)
void ClientReplicator::ProcessInstanceEntry(uint32_t NetId, uint32_t ParentNetId,
                                             const std::string& ClassName, const std::string& Name,
                                             std::vector<std::pair<std::string, sol::object>> Props) {
    InstanceRef Parent = ParentNetId == 0 ? DataModel::Get() : Instance::FindByNetId(ParentNetId);
    if (!Parent) {
        std::ostringstream Detail;
        Detail << "queued for retry to parent: " << ClassName;
        m_log->Info("welp ", Detail.str());
        m_pendingAdds.push_back({ NetId, ParentNetId, ClassName, Name,
                                   std::move(Props), std::chrono::steady_clock::now() });
        return;
    }

    InstanceRef Inst = ApplyInstanceAdded(NetId, ParentNetId, ClassName, Name);
    if (!Inst) return;

    for (auto& [PropName, Value] : Props) ApplyProperty(Inst, PropName, Value);
}

// checked every Poll() — resolves anything whose ParentNetId has shown
// up since it was queued, drops (with a warning, not silently) anything
// stuck past kPendingAddTimeoutSec
void ClientReplicator::RetryPendingAdds() {
    if (m_pendingAdds.empty()) return;

    auto Now = std::chrono::steady_clock::now();
    std::vector<PendingInstanceAdd> StillPending;
    StillPending.reserve(m_pendingAdds.size());

    for (auto& P : m_pendingAdds) {
        InstanceRef Parent = P.ParentNetId == 0 ? DataModel::Get() : Instance::FindByNetId(P.ParentNetId);
        if (Parent) {
            std::ostringstream Detail;
            Detail << "parenting " << P.Name;
            m_log->Info("welp ", Detail.str());
            InstanceRef Inst = ApplyInstanceAdded(P.NetId, P.ParentNetId, P.ClassName, P.Name);
            if (Inst)
                for (auto& [PropName, Value] : P.Props) ApplyProperty(Inst, PropName, Value);
            continue;
        }

        double ElapsedSec = std::chrono::duration<double>(Now - P.QueuedAt).count();
        if (ElapsedSec > kPendingAddTimeoutSec) {
            std::ostringstream Detail;
            Detail << "dropping instance: " << P.Name;
            m_log->Info("welp ", Detail.str());
            
            continue; // drop it for real dis time
        }

        StillPending.push_back(std::move(P));
    }

    m_pendingAdds = std::move(StillPending);
}

// same shape as RetryPendingAdds above, just for a property's VALUE
// instead of an instance's PARENT
void ClientReplicator::RetryPendingPropertyChanges() {
    if (m_pendingPropertyChanges.empty()) return;

    auto Now = std::chrono::steady_clock::now();
    std::vector<PendingPropertyChange> StillPending;
    StillPending.reserve(m_pendingPropertyChanges.size());

    for (auto& P : m_pendingPropertyChanges) {
        auto Referenced = Instance::FindByNetId(P.ReferencedNetId);
        if (Referenced) {
            std::cout << "[ClientReplicator]   property retry resolved: NetId=" << P.TargetNetId
                       << " ." << P.PropName << " -> NetId=" << P.ReferencedNetId << "\n";
            auto Target = Instance::FindByNetId(P.TargetNetId);
            if (Target) {
                sol::object Value = ClassRegistry::Get().Push(Referenced, KakaScheduler::Get().GetLua().lua_state());
                ApplyProperty(Target, P.PropName, Value);
            }
            continue; // resolved — dont requeue
        }

        double ElapsedSec = std::chrono::duration<double>(Now - P.QueuedAt).count();
        if (ElapsedSec > kPendingAddTimeoutSec) {
            std::cerr << "[ClientReplicator]   giving up on property NetId=" << P.TargetNetId
                       << " ." << P.PropName << " — referenced NetId=" << P.ReferencedNetId
                       << " never resolved after " << kPendingAddTimeoutSec << "s\n";
            continue; // drop it for real dis time
        }

        StillPending.push_back(std::move(P));
    }

    m_pendingPropertyChanges = std::move(StillPending);
}

void ClientReplicator::Poll() {
    ReplicatorBase::Poll();
    RetryPendingAdds();
    RetryPendingPropertyChanges();
}

void ClientReplicator::OnPacketReceived(ConnId From, PacketSignal Signal, Deserializer& D) {
    switch (Signal) {
    case PacketSignal::Welcome: {
        std::string Msg = D.ReadString();
        std::cout << "[ClientReplicator] Welcome from server: " << Msg << "\n";
        if (m_log) m_log->Info("Welcome", Msg);
        break;
    }
    case PacketSignal::Kick: {
        std::string Reason = D.ReadString();
        std::cout << "[ClientReplicator] Kicked: " << Reason << "\n";
        if (m_log) m_log->Warn("Kicked", Reason);
        m_kicked = true; // da GNS close dat follows would report it a 2nd time, wif da truncated reason
        if (OnDisconnectedFromServer) OnDisconnectedFromServer(Reason);
        break;
    }
    case PacketSignal::Pong:
        // da server is alive
        break;
    case PacketSignal::Snapshot: {
        // chunked — server sends da tree in 64-entry chunks (one monolithic
        // message crosses GNS's 512KB ceiling at a few thousand parts and
        // gets silently REJECTED). chunks arrive in order (GNS reliable),
        // per-entry handling is identical to da old single-packet loop,
        // and m_pendingAdds makes order-of-entries irrelevant anyway
        uint32_t ChunkIdx   = D.ReadUInt32();
        uint32_t ChunkTotal = D.ReadUInt32();
        uint32_t Count      = D.ReadUInt32();
        std::cout << "[ClientReplicator] Snapshot chunk " << (ChunkIdx + 1) << "/"
                  << ChunkTotal << " (" << Count << " entries)\n";

        for (uint32_t i = 0; i < Count; i++) {
            uint32_t NetId       = D.ReadUInt32();
            uint32_t ParentNetId = D.ReadUInt32();
            std::string ClassName = D.ReadString();
            std::string Name      = D.ReadString();

            // gotta read props regardless of whether da parent resolves —
            // ProcessInstanceEntry decides queue-vs-apply, but either way
            // da stream has to stay in sync for every entry after dis one
            uint32_t PropCount = D.ReadUInt32();
            std::vector<std::pair<std::string, sol::object>> Props;
            Props.reserve(PropCount);
            for (uint32_t p = 0; p < PropCount; p++) {
                std::string PropName = D.ReadString();
                auto Value = LuaArgSerializer::DeserializeArg(D, KakaScheduler::Get().GetLua());
                Props.emplace_back(std::move(PropName), Value);
            }

            ProcessInstanceEntry(NetId, ParentNetId, ClassName, Name, std::move(Props));
        }
        break;
    }
    case PacketSignal::SnapshotFinished:
        std::cout << "[ClientReplicator] Snapshot finished\n";
        if (m_log) m_log->Info("Snapshot finished");
        // "game has fully loaded" milestone — runs every LocalScript
        // dat was waiting (see LocalScript.hpp), only ever fires once
        LocalScript::NotifyGameLoaded();
        break;
    case PacketSignal::LocalPlayer: {
        uint32_t NetId = D.ReadUInt32();
        auto LocalPlayerInst = std::dynamic_pointer_cast<Player>(Instance::FindByNetId(NetId));
        auto PlayersService  = std::dynamic_pointer_cast<Players>(
            DataModel::Get()->FindFirstChild("Players"));

        if (!LocalPlayerInst || !PlayersService) {
            std::cerr << "[ClientReplicator] LocalPlayer: cant resolve Player NetId "
                    << NetId << " or game.Players isnt a real Players object\n";
            break;
        }

        PlayersService->SetLocalPlayer(LocalPlayerInst);
        std::cout << "[ClientReplicator] LocalPlayer set: " << LocalPlayerInst->GetName() << "\n";

        // StarterGui -> PlayerGui - i hate this shit
        auto Gui = std::dynamic_pointer_cast<PlayerGui>(LocalPlayerInst->FindFirstChild("PlayerGui"));
        auto Starter = std::dynamic_pointer_cast<StarterGui>(DataModel::Get()->FindFirstChild("StarterGui"));
        if (Gui && Starter && Starter->GetCopyOnPlayerJoin()) {
            for (auto& Child : Starter->GetChildren()) {
                auto Copy = Child->Clone();
                if (Copy) Copy->SetParent(Gui);
            }
        }
        break;
    }
    case PacketSignal::InstanceAdded: {
        uint32_t NetId       = D.ReadUInt32();
        uint32_t ParentNetId = D.ReadUInt32();
        std::string ClassName = D.ReadString();
        std::string Name      = D.ReadString();

        // current props come along (see CollectReplicatedProps on da
        // server) — Size/CFrame set before .Parent would never fire
        // InstanceChanged otherwise
        uint32_t PropCount = D.ReadUInt32();
        std::vector<std::pair<std::string, sol::object>> Props;
        Props.reserve(PropCount);
        for (uint32_t p = 0; p < PropCount; p++) {
            std::string PropName = D.ReadString();
            auto Value = LuaArgSerializer::DeserializeArg(D, KakaScheduler::Get().GetLua());
            Props.emplace_back(std::move(PropName), Value);
        }

        ProcessInstanceEntry(NetId, ParentNetId, ClassName, Name, std::move(Props));
        break;
    }
    case PacketSignal::InstanceRemoved: {
        uint32_t NetId = D.ReadUInt32();
        auto Inst = Instance::FindByNetId(NetId);
        if (Inst) {
            // fired BEFORE Destroy() so PlayerRemoving handlers can still
            // read da Player's own properties
            if (Inst->IsA("Player")) {
                auto PlayersService = std::dynamic_pointer_cast<Players>(DataModel::Get()->FindFirstChild("Players"));
                if (PlayersService) {
                    lua_State* L = KakaScheduler::Get().GetLua().lua_state();
                    sol::object PlayerObj = ClassRegistry::Get().Push(Inst, L);
                    PlayersService->PlayerRemoving.Fire({ PlayerObj });
                }
            }
            Inst->Destroy();
        }
        break;
    }
    case PacketSignal::InstanceChanged: {
        uint32_t NetId = D.ReadUInt32();
        std::string PropName = D.ReadString();

        auto Inst = Instance::FindByNetId(NetId);
        if (!Inst)
            std::cerr << "[ClientReplicator] InstanceChanged for unknown NetId " << NetId << "\n";
        // value bytes consumed inside eider way — see ApplyChangeValue
        ApplyChangeValue(Inst, PropName, D);
        break;
    }
    case PacketSignal::BatchedInstanceChanged: {
        // server's 20Hz dirty-set flush — one packet, many instances,
        // many props each. last-write-wins per prop
        uint32_t EntryCount = D.ReadUInt32();
        for (uint32_t e = 0; e < EntryCount; e++) {
            uint32_t NetId = D.ReadUInt32();
            uint32_t PropCount = D.ReadUInt32();
            auto Inst = Instance::FindByNetId(NetId);
            if (!Inst) {
                // warn once for da whole entry, not once per prop —
                // ApplyChangeValue consumes every value so da rest of
                // da packet stays aligned
                std::cerr << "[ClientReplicator] BatchedInstanceChanged: unknown NetId " << NetId
                           << " (" << PropCount << " props skipped)\n";
            }
            for (uint32_t p = 0; p < PropCount; p++) {
                std::string PropName = D.ReadString();
                ApplyChangeValue(Inst, PropName, D);
            }
        }
        break;
    }
    case PacketSignal::NetworkOwnerChanged: {
        uint32_t NetId  = D.ReadUInt32();
        bool     IsOwner = D.ReadBool();
        if (IsOwner) {
            m_ownedNetIds.insert(NetId);
            std::cout << "[ClientReplicator] now own NetId " << NetId << "\n";
        } else {
            m_ownedNetIds.erase(NetId);
            std::cout << "[ClientReplicator] no longer own NetId " << NetId << "\n";
        }
        break;
    }
    case PacketSignal::RemoteEvent: {
        uint32_t netId = D.ReadUInt32();
        auto args = LuaArgSerializer::DeserializeArgs(D, KakaScheduler::Get().GetLua());
        NetworkEvent::DispatchFire(netId, From, args, /*IsServerSide=*/false);
        break;
    }
    case PacketSignal::RemoteFunction: {
        uint8_t subtype = D.ReadByte();
        uint32_t netId  = D.ReadUInt32();
        uint64_t reqId  = D.ReadUInt64();
        auto args = LuaArgSerializer::DeserializeArgs(D, KakaScheduler::Get().GetLua());
        if (subtype == 0)
            NetworkEvent::DispatchInvokeRequest(netId, From, reqId, args, /*IsServerSide=*/false);
        else
            NetworkEvent::DispatchInvokeResponse(reqId, args);
        break;
    }
    default:
        if (m_log)
            m_log->Warn("Unknown packet", std::to_string(static_cast<int>(Signal)));
        break;
    }
}

void ClientReplicator::OnConnected() {
    std::cout << "[ClientReplicator] Connected to server\n";
    if (m_log) m_log->Info("Connected to server");
    if (OnConnectedToServer) OnConnectedToServer();
}

void ClientReplicator::OnDisconnected(const std::string& Reason) {
    if (m_kicked) return; // already reported via da Kick packet, wif da full reason
    std::cout << "[ClientReplicator] Disconnected: " << Reason << "\n";
    if (m_log) m_log->Warn("Disconnected", Reason);
    if (OnDisconnectedFromServer) OnDisconnectedFromServer(Reason);
}