/*
    SlateX - 2026
*/
#include "ServerReplicator.hpp"
#include "../Shared/NetworkEvent.hpp"
#include "../Shared/LuaArgSerializer.hpp"
#include "../Shared/Players.hpp"
#include "../../Engine/Scripting/KakaScheduler.hpp"
#include "../../Engine/FemkaDM/DataModel.hpp"
#include "../../Engine/Reflection/Reflection.hpp"
#include "../../Engine/Reflection/PropTraits.hpp"
#include "../../Engine/FemkaDM/Player.hpp"
#include "../../Engine/FemkaDM/BasePart.hpp"
#include <iostream>
#include <vector>

ServerReplicator* ServerReplicator::s_active = nullptr;

ServerReplicator::ServerReplicator(std::unique_ptr<ITransport> Transport)
    : ReplicatorBase(std::move(Transport)) {
    m_log = slDBG::NewLog("Logs/ServerReplicator.log", "ServerReplicator");
}

bool ServerReplicator::Start(uint16_t Port) {
    bool Ok = m_transport->StartServer(Port);
    if (Ok) {
        s_active = this;
        m_lastDirtyFlush = std::chrono::steady_clock::now();
        WatchRoot(DataModel::Get());

        // Player:Kick(reason) -> here
        Player::SetKickHandler([this](uint64_t Conn, const std::string& Reason) {
            QueueKick(static_cast<ConnId>(Conn), Reason);
        });
    }
    return Ok;
}

void ServerReplicator::QueueKick(ConnId Conn, const std::string& Reason) {
    for (auto& K : m_pendingKicks)
        if (K.Conn == Conn) return; // already on da list, first reason wins
    m_pendingKicks.push_back({ Conn, Reason.substr(0, 512) });
}

void ServerReplicator::ProcessPendingKicks() {
    if (m_pendingKicks.empty()) return;
    auto Kicks = std::move(m_pendingKicks);
    m_pendingKicks.clear();

    for (auto& K : Kicks) {
        std::cout << "[ServerReplicator] Kicking " << K.Conn << ": " << K.Reason << "\n";
        if (m_log) m_log->Warn("Kick", std::to_string(K.Conn) + ": " + K.Reason);

        // da packet carries da FULL reason (GNS's own close-reason string
        // is capped at 127 chars), da close after it flushes it out
        Serializer S;
        S.WriteString(K.Reason);
        m_transport->SendTo(K.Conn, PacketSignal::Kick, S);
        m_transport->Kick(K.Conn, K.Reason);

        // we closed it ourselves, so GNS wont report it back — run da
        // normal disconnect path by hand (PlayerRemoving + Destroy)
        OnClientDisconnected(K.Conn, "Kicked: " + K.Reason);
    }
}

void ServerReplicator::Poll() {
    ReplicatorBase::Poll();
    ProcessPendingKicks();

    // empty set keeps pushing da flush deadline forward, so da first
    // marked change flushes kDirtyFlushIntervalSec after ITSELF, not
    // after whatever ancient deadline was last armed
    auto Now = std::chrono::steady_clock::now();
    if (m_dirtyProps.empty()) { m_lastDirtyFlush = Now; return; }
    if (std::chrono::duration<double>(Now - m_lastDirtyFlush).count() < kDirtyFlushIntervalSec) return;
    m_lastDirtyFlush = Now;
    FlushDirtyChanges();
}

// --- tree watching ---

void ServerReplicator::WatchRoot(InstanceRef Root) {
    Root->OnChildAdded = [this](InstanceRef Child) {
        WatchAndMaybeBroadcast(Child, /*Broadcast=*/true);
    };

    // whatever's already sitting under root (da default services) — just
    // watch it, dont broadcast, nobody's connected yet at this point
    for (auto& Child : Root->GetChildren())
        WatchAndMaybeBroadcast(Child, /*Broadcast=*/false);
}

void ServerReplicator::WatchAndMaybeBroadcast(InstanceRef Inst, bool Broadcast) {
    // FilterMode::Server means it never leaves the server, da whole subtree
    // included — dont assign a NetId, dont hook anything, dont recurse
    if (Inst->GetFilterMode() == FilterMode::Server) {
        std::cout << "[ServerReplicator] WatchAndMaybeBroadcast: skipping '" << Inst->GetName()
                   << "' (" << Inst->GetClassName() << "), FilterMode::Server\n";
        return;
    }

    bool WasNew = Inst->GetNetId() == 0;
    if (WasNew)
        Inst->SetNetId(AllocateNetId());

    std::cout << "[ServerReplicator] watching '" << Inst->GetName()
               << "' (" << Inst->GetClassName() << "), NetId=" << Inst->GetNetId()
               << (WasNew ? " (new)" : " (already had it)")
               << ", broadcast=" << (Broadcast ? "true" : "false") << "\n";

    Inst->OnChildAdded = [this](InstanceRef Child) {
        WatchAndMaybeBroadcast(Child, /*Broadcast=*/true);
    };
    Inst->OnDestroyed = [this](InstanceRef Removed) {
        BroadcastInstanceRemoved(Removed);
    };
    // property changes go into da dirty set now, flushed at 20Hz as one
    // batched packet — see MarkInstanceChanged/FlushDirtyChanges in da
    // header for why per-change broadcast doesnt scale
    Inst->OnChanged = [this, Inst](const std::string& PropName) {
        MarkInstanceChanged(Inst, PropName);
    };

    if (Broadcast)
        BroadcastInstanceAdded(Inst);

    // recurse into whatever was already parented under Inst before it
    // showed up here — Clone()/manual SetParent chains can hand us a whole
    // pre-built subtree in one AddChild call, gotta catch all of it
    for (auto& Child : Inst->GetChildren())
        WatchAndMaybeBroadcast(Child, Broadcast);
}

// --- snapshot ---

namespace {
    // same property-walk as before, just collecting EVERY replicated prop —
    // snapshot needs da full current state of each instance, not just
    // hierarchy. without dis, a Part freshly added to a LATE-joining
    // client's snapshot shows up at whatever da DEFAULT CFrame/Size happen
    // to be (identity/1x1x1), since nothing has actually "changed" from
    // dis client's point of view yet
    void CollectReplicatedProps(InstanceRef Inst, Serializer& S, sol::state& Lua) {
        std::vector<const PropertyDescriptor*> Props;
        std::string ClassName = Inst->GetClassName();
        while (!ClassName.empty()) {
            const ClassDescriptor* Desc = ClassRegistry::Get().Find(ClassName);
            if (!Desc) break;
            for (auto& M : Desc->members)
                if (M.replicated && M.getLua) Props.push_back(&M);
            ClassName = Desc->baseClassName;
        }

        S.WriteUInt32(static_cast<uint32_t>(Props.size()));
        for (auto* P : Props) {
            S.WriteString(P->name);
            sol::object Value = P->getLua(Inst.get(), Lua.lua_state());
            LuaArgSerializer::SerializeArg(S, Value);
        }
    }

    // pass 1 — count NetId'd instances under Node. No serialization, so
    // ChunkTotal is known before da first chunk leaves and every chunk
    // header can say "i/N" honestly
    void CountSnapshotEntries(InstanceRef Node, uint32_t& Count) {
        for (auto& Child : Node->GetChildren()) {
            if (Child->GetNetId() != 0) Count++;
            CountSnapshotEntries(Child, Count);
        }
    }

    // one instance's full snapshot row — shared by da chunk walk
    void WriteInstanceEntry(InstanceRef Child, Serializer& S, sol::state& Lua) {
        auto Parent = Child->GetParent();
        S.WriteUInt32(Child->GetNetId());
        S.WriteUInt32(Parent ? Parent->GetNetId() : 0);
        S.WriteString(Child->GetClassName());
        S.WriteString(Child->GetName());
        CollectReplicatedProps(Child, S, Lua);
    }
}

void ServerReplicator::SendSnapshotTo(ConnId Conn) {
    // 64 entries x ~300-400B worst-case props ≈ ~25KB per chunk — safely
    // under GNS's 512KB per-message ceiling AND small enough dat GNS
    // never leans on its own internal fragmentation/latency path. da old
    // single-packet snapshot was ~300KB+ at 2000 parts and simply never
    // left da building
    constexpr uint32_t kEntriesPerChunk = 64;

    uint32_t Total = 0;
    CountSnapshotEntries(DataModel::Get(), Total);
    uint32_t ChunkTotal = (Total + kEntriesPerChunk - 1) / kEntriesPerChunk;

    uint32_t ChunkIdx = 0;
    uint32_t InChunk  = 0;
    Serializer Chunk;

    auto SendChunk = [&]() {
        if (InChunk == 0) return;
        Serializer H;
        H.WriteUInt32(ChunkIdx);
        H.WriteUInt32(ChunkTotal);
        H.WriteUInt32(InChunk);
        H.WriteRawBuffer(Chunk.GetBuffer());
        m_transport->SendTo(Conn, PacketSignal::Snapshot, H);
        ChunkIdx++;
        InChunk = 0;
        Chunk = Serializer{}; // fresh buffer — if Serializer isnt movable,
                              // give it a Clear() and call dat instead
    };

    std::function<void(InstanceRef)> Walk = [&](InstanceRef Node) {
        for (auto& Child : Node->GetChildren()) {
            if (Child->GetNetId() != 0) {
                WriteInstanceEntry(Child, Chunk, KakaScheduler::Get().GetLua());
                InChunk++;
                if (InChunk >= kEntriesPerChunk) SendChunk();
            }
            Walk(Child);
        }
    };
    Walk(DataModel::Get());
    SendChunk(); // tail chunk, possibly da only one on a tiny map

    std::cout << "[ServerReplicator] Snapshot: " << Total << " entries in "
              << ChunkTotal << " chunks -> conn " << Conn << "\n";

    Serializer Done;
    m_transport->SendTo(Conn, PacketSignal::SnapshotFinished, Done);
}

void ServerReplicator::BroadcastInstanceAdded(InstanceRef Inst) {
    auto Parent = Inst->GetParent();
    Serializer S;
    S.WriteUInt32(Inst->GetNetId());
    S.WriteUInt32(Parent ? Parent->GetNetId() : 0);
    S.WriteString(Inst->GetClassName());
    S.WriteString(Inst->GetName());

    // Size/CFrame/etc usually get set BEFORE .Parent (Instance.new() ->
    // set props -> set Parent, da normal order every script uses), so
    // OnChanged isnt even hooked up yet when dose setters fire — send da
    // current state right here, same as CollectReplicatedProps does for
    // da snapshot
    CollectReplicatedProps(Inst, S, KakaScheduler::Get().GetLua());

    m_transport->SendToAll(PacketSignal::InstanceAdded, S);
}

void ServerReplicator::BroadcastInstanceRemoved(InstanceRef Inst) {
    if (Inst->GetNetId() == 0) return; // never replicated, nothing to tell anyone

    Serializer S;
    S.WriteUInt32(Inst->GetNetId());
    m_transport->SendToAll(PacketSignal::InstanceRemoved, S);
}

// --- dirty-set replication ---

void ServerReplicator::MarkInstanceChanged(InstanceRef Inst, const std::string& PropName) {
    if (Inst->GetNetId() == 0) return; // never replicated, nothing to track

    // already marked dis flush window = nothing to do. dis is da hot path:
    // 600 moving parts x 3 props x every physics step, and da class-registry
    // walk below (string copies + map lookups) used to run for ALL of dem
    auto Already = m_dirtyProps.find(Inst->GetNetId());
    if (Already != m_dirtyProps.end() && Already->second.count(PropName)) return;

    if (PropName == "Name") { m_dirtyProps[Inst->GetNetId()].insert("Name"); return; }

    // replicated-prop filter at MARK time — keeps non-replicated noise
    // out of da dirty set entirely, same walk BroadcastInstanceChanged
    // used to do at SEND time
    std::string ClassName = Inst->GetClassName();
    while (!ClassName.empty()) {
        const ClassDescriptor* Desc = ClassRegistry::Get().Find(ClassName);
        if (!Desc) break;
        const PropertyDescriptor* Prop = Desc->FindProp(PropName);
        if (Prop) {
            if (Prop->replicated && Prop->getLua)
                m_dirtyProps[Inst->GetNetId()].insert(PropName);
            return;
        }
        ClassName = Desc->baseClassName;
    }
}

void ServerReplicator::FlushDirtyChanges() {
    auto& Lua = KakaScheduler::Get().GetLua();

    // resolve pass first — instances can die between mark and flush, and
    // EntryCount has to match what we actually write or da client's
    // stream desyncs on da first dead entry
    std::vector<std::pair<InstanceRef, const std::unordered_set<std::string>*>> Live;
    Live.reserve(m_dirtyProps.size());
    for (auto& [NetId, Props] : m_dirtyProps) {
        if (auto Inst = Instance::FindByNetId(NetId))
            Live.push_back({ Inst, &Props });
    }
    if (Live.empty()) { m_dirtyProps.clear(); return; }

    Serializer S;
    S.WriteUInt32(static_cast<uint32_t>(Live.size()));
    for (auto& [Inst, Props] : Live) {
        S.WriteUInt32(Inst->GetNetId());
        S.WriteUInt32(static_cast<uint32_t>(Props->size()));
        for (const auto& Name : *Props) {
            S.WriteString(Name);
            sol::object Value;
            if (Name == "Name") {
                // Name aint a Reflection property — its built straight into
                // Instance's own sol2 usertype, grab it directly
                Value = sol::make_object(Lua, Inst->GetName());
            } else {
                std::string ClassName = Inst->GetClassName();
                const PropertyDescriptor* Prop = nullptr;
                while (!ClassName.empty()) {
                    const ClassDescriptor* Desc = ClassRegistry::Get().Find(ClassName);
                    if (!Desc) break;
                    Prop = Desc->FindProp(Name);
                    if (Prop) break;
                    ClassName = Desc->baseClassName;
                }
                // prop vanished between mark and flush — nil keeps da
                // stream aligned, client's ApplyProperty ignores nils
                Value = (Prop && Prop->getLua)
                    ? Prop->getLua(Inst.get(), Lua.lua_state())
                    : sol::make_object(Lua, nullptr);
            }
            LuaArgSerializer::SerializeArg(S, Value);
        }
    }
    m_transport->SendToAll(PacketSignal::BatchedInstanceChanged, S);
    m_dirtyProps.clear();
}

// --- client-driven packets ---

void ServerReplicator::NotifyOwnerChanged(InstanceRef Inst, InstanceRef OldOwner, InstanceRef NewOwner) {
    auto NotifyOne = [&](InstanceRef OwnerInst, bool IsOwner) {
        auto P = std::dynamic_pointer_cast<Player>(OwnerInst);
        if (!P) return; // server-owned (nullptr) has nobody to tell

        Serializer S;
        S.WriteUInt32(Inst->GetNetId());
        S.WriteBool(IsOwner);
        m_transport->SendTo(static_cast<ConnId>(P->GetConnId()), PacketSignal::NetworkOwnerChanged, S);
    };

    if (OldOwner) NotifyOne(OldOwner, false); // "you dont own dis anymore"
    if (NewOwner) NotifyOne(NewOwner, true);  // "you do now"
}

void ServerReplicator::OnPacketReceived(ConnId From, PacketSignal Signal, Deserializer& D) {
    switch (Signal) {
    case PacketSignal::Ping: {
        // da polite response
        Serializer S;
        m_transport->SendTo(From, PacketSignal::Pong, S);
        break;
    }
    case PacketSignal::RemoteEvent: {
        uint32_t netId = D.ReadUInt32();
        auto args = LuaArgSerializer::DeserializeArgs(D, KakaScheduler::Get().GetLua());
        NetworkEvent::DispatchFire(netId, From, args, /*IsServerSide=*/true);
        break;
    }
    case PacketSignal::RemoteFunction: {
        uint8_t subtype = D.ReadByte();
        uint32_t netId  = D.ReadUInt32();
        uint64_t reqId  = D.ReadUInt64();
        auto args = LuaArgSerializer::DeserializeArgs(D, KakaScheduler::Get().GetLua());
        if (subtype == 0)
            NetworkEvent::DispatchInvokeRequest(netId, From, reqId, args, /*IsServerSide=*/true);
        else
            NetworkEvent::DispatchInvokeResponse(reqId, args);
        break;
    }
    case PacketSignal::OwnerCFrameUpdate: {
        uint32_t NetId = D.ReadUInt32();
        std::string Blob = D.ReadString();

        auto Inst = Instance::FindByNetId(NetId);
        auto Part = std::dynamic_pointer_cast<BasePart>(Inst);
        if (!Part) {
            std::cerr << "[ServerReplicator] OwnerCFrameUpdate for non-Part NetId " << NetId << "\n";
            break;
        }

        // trust nobody — verify da SENDING connection is actually da
        // current owner before touching anything. without dis, ANY
        // client could puppet ANY part just by sending dis packet,
        // owned or not — da whole point of network ownership is dat
        // only da designated owner gets to drive it
        auto Owner = std::dynamic_pointer_cast<Player>(Part->GetNetworkOwner());
        auto Sender = Player::FindByConnId(static_cast<uint64_t>(From));
        if (!Owner || !Sender || Owner != Sender) {
            std::cerr << "[ServerReplicator] OwnerCFrameUpdate from non-owner, ignoring (NetId="
                       << NetId << ")\n";
            break;
        }

        // applying dis server-side fires SetCFrame -> NotifyChanged ->
        // MarkInstanceChanged -> 20Hz batched broadcast. every OTHER
        // client (and da owner demselves, harmlessly behind
        // m_applyingRemote) gets it via da usual path, no special-case
        // broadcast code needed here
        Part->SetCFrame(PropTraits<CFrame>::Deserialize(Blob));
        break;
    }
    default:
        if (m_log)
            m_log->Warn("Unknown packet", std::to_string(static_cast<int>(Signal)));
        break;
    }
}

void ServerReplicator::OnClientConnected(ConnId Conn) {
    std::cout << "[ServerReplicator] Client connected: " << Conn << "\n";
    if (m_log) m_log->Info("Client connected", std::to_string(Conn));

    // da welcome message
    Serializer S;
    S.WriteString("hello from server");
    m_transport->SendTo(Conn, PacketSignal::Welcome, S);

    // create da Player for dis connection — naming is just a placeholder
    // ("PlayerNNN") since dere's no real auth handshake feeding a username
    // into da join flow yet, dat's a separate piece of work
    auto PlayersService = std::dynamic_pointer_cast<Players>(
        DataModel::Get()->FindFirstChild("Players"));

    if (PlayersService) {
        auto NewPlayer = std::make_shared<Player>();
        NewPlayer->SetConnId(static_cast<uint64_t>(Conn));
        NewPlayer->SetName("Player" + std::to_string(Conn));
        NewPlayer->SetParent(PlayersService);
        // ^ AddChild fires here -> Players's OnChildAdded (hooked back in
        // WatchRoot, Players is one of da default services) ->
        // WatchAndMaybeBroadcast assigns a NetId and broadcasts
        // InstanceAdded to EVERY connected client, dis brand new one
        // included. da snapshot below also lists dis same Player — see
        // ApplyInstanceAdded's "already known" guard on da client side for
        // why dat double-delivery is harmless, not a duplicate.

        PlayersService->PlayerAdded.Fire({
            ClassRegistry::Get().Push(NewPlayer, KakaScheduler::Get().GetLua().lua_state())
        });

        // snapshot FIRST (chunked now — see SendSnapshotTo) — it's what
        // actually creates dis same Player instance client-side.
        // LocalPlayer packet AFTER, so by da time da client tries
        // Instance::FindByNetId() for it, da instance already exists
        SendSnapshotTo(Conn);

        Serializer LP;
        LP.WriteUInt32(NewPlayer->GetNetId());
        m_transport->SendTo(Conn, PacketSignal::LocalPlayer, LP);
    } else {
        std::cerr << "[ServerReplicator] game.Players isnt a real Players object, skipping Player creation\n";
        SendSnapshotTo(Conn);
    }
}

void ServerReplicator::OnClientDisconnected(ConnId Conn, const std::string& Reason) {
    std::cout << "[ServerReplicator] Client disconnected: " << Reason << "\n";
    if (m_log) m_log->Info("Client disconnected", Reason);

    auto DisconnectedPlayer = Player::FindByConnId(static_cast<uint64_t>(Conn));
    if (DisconnectedPlayer) {
        auto PlayersService = std::dynamic_pointer_cast<Players>(
            DataModel::Get()->FindFirstChild("Players"));
        if (PlayersService) {
            PlayersService->PlayerRemoving.Fire({
                ClassRegistry::Get().Push(DisconnectedPlayer, KakaScheduler::Get().GetLua().lua_state())
            });
        }
        // Destroy() fires OnDestroyed -> BroadcastInstanceRemoved, already
        // wired generically back in WatchAndMaybeBroadcast
        DisconnectedPlayer->Destroy();
    }
}