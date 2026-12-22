/*
    SlateX - 2026
*/
#pragma once
#include "ReplicatorBase.hpp"
#include "../../Engine/FemkaDM/Instance.hpp"
#include <unordered_map>
#include <unordered_set>
#include <chrono>
#include <string>
#include <functional>
#include <vector>

// server-side replicator
// handles client connections, datamodel replication, NetworkEvent traffic
class ServerReplicator : public ReplicatorBase {
public:
    explicit ServerReplicator(std::unique_ptr<ITransport> Transport);

    // start listening — this is where the party begins
    bool Start(uint16_t Port);

    // the currently running ServerReplicator, if any — lets NetworkEvent
    // (which lives in Network, same as this class) reach a live connection
    // without Network having to depend on Runtime::Engine
    static ServerReplicator* GetActive() { return s_active; }

    // base Poll + timed flush of da dirty-property set — called every
    // frame by Engine::Poll(), same single-threaded loop as everything else
    void Poll() override;

    // called from LuaVM's SetNetworkOwner binding — tells da OLD owner
    // (if any) "you dont own dis anymore" and da NEW owner (if any) "you
    // do now", each a targeted packet to just dat one connection, not a
    // broadcast. Either can be nullptr (server-owned has no Player to tell)
    void NotifyOwnerChanged(InstanceRef Inst, InstanceRef OldOwner, InstanceRef NewOwner);

protected:
    void OnPacketReceived(ConnId From, PacketSignal Signal, Deserializer& D) override;
    void OnClientConnected(ConnId Conn) override;
    void OnClientDisconnected(ConnId Conn, const std::string& Reason) override;

private:
    static ServerReplicator* s_active;

    // Player:Kick() queues here, Poll() does da real work next frame
    struct PendingKick { ConnId Conn; std::string Reason; };
    std::vector<PendingKick> m_pendingKicks;
    void QueueKick(ConnId Conn, const std::string& Reason);
    void ProcessPendingKicks();

    // hooks Root's own OnChildAdded (root never gets a NetId itself — its
    // children's ParentNetId in the wire format is just 0, no need for root
    // to have a real id), then walks whatever's already parented under it
    void WatchRoot(InstanceRef Root);

    // da actual workhorse — assigns a NetId, hooks OnChildAdded/OnDestroyed
    // for future changes, recurses into existing children, and (if Broadcast
    // is true) tells every connected client about it right now. Broadcast
    // is false during the initial startup walk (nobody's connected yet
    // anyway) and true for anything discovered live afterwards.
    //
    // skips the whole subtree without assigning anything if Inst's
    // FilterMode is Server — that's the point of FilterMode::Server
    void WatchAndMaybeBroadcast(InstanceRef Inst, bool Broadcast);

    // sends da full current tree to one freshly connected client, in
    // chunks — a single monolithic Snapshot message crosses GNS's 512KB
    // per-message ceiling at a few thousand parts, gets REJECTED at
    // SendMessageToConnection, and (before SendRaw grew a voice) nobody
    // ever found out. Chunks of 64 entries ≈ 15-30KB each: ~3% of da cap,
    // and small enough to never lean on GNS's internal fragmentation path
    void SendSnapshotTo(ConnId Conn);

    void BroadcastInstanceAdded(InstanceRef Inst);
    void BroadcastInstanceRemoved(InstanceRef Inst);

    // --- dirty-set replication (replaces per-change BroadcastInstanceChanged) ---
    //
    // OnChanged now marks (NetId, prop) into m_dirtyProps; a 20Hz timed
    // flush re-reads da CURRENT value and broadcasts one BatchedInstanceChanged
    // packet to everyone. Two wins:
    //   1. burst changes collapse — a part dat moved 5x between flushes
    //      costs ONE entry (state sync, not event sync, last-write-wins)
    //   2. one packet per flush instead of one per change per part —
    //      1000 moving parts @ 60Hz was 60k packets/sec of pure overhead
    // Structure changes (InstanceAdded/Removed) stay immediate, only
    // property VALUES can be up to 50ms stale — da correct split
    void MarkInstanceChanged(InstanceRef Inst, const std::string& PropName);
    void FlushDirtyChanges();

    // NetId -> prop names changed since last flush
    std::unordered_map<uint32_t, std::unordered_set<std::string>> m_dirtyProps;

    static constexpr double kDirtyFlushIntervalSec = 0.05; // 20 Hz
    std::chrono::steady_clock::time_point m_lastDirtyFlush;

    // simple counter, starts at 1 — 0 is reserved for "no NetId" / "root"
    uint32_t AllocateNetId() { return m_nextNetId++; }
    uint32_t m_nextNetId = 1;
};