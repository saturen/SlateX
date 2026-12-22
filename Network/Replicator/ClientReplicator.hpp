/*
    SlateX - 2026
*/
#pragma once
#include "ReplicatorBase.hpp"
#include "../../Engine/FemkaDM/Instance.hpp"
#include <sol/sol.hpp>
#include <functional>
#include <string>
#include <unordered_set>
#include <chrono>
#include <vector>
#include <utility>

// client-side replicator
// connects to server, handles datamodel replication, NetworkEvent traffic
class ClientReplicator : public ReplicatorBase {
public:
    explicit ClientReplicator(std::unique_ptr<ITransport> Transport);

    // connect to server
    bool Connect(const std::string& Host, uint16_t Port);

    // called when we connect successfully
    std::function<void()> OnConnectedToServer;

    // called when we get kicked or disconnected
    std::function<void(const std::string&)> OnDisconnectedFromServer;

    // the currently running ClientReplicator, if any — lets NetworkEvent
    // (which lives in Network, same as this class) reach a live connection
    // without Network having to depend on Runtime::Engine
    static ClientReplicator* GetActive() { return s_active; }

    // base Poll() + retrying anything stuck in m_pendingAdds — called
    // every frame by Engine::Poll(), same single-threaded loop as
    // everything else here, no separate thread involved
    void Poll() override;

protected:
    void OnPacketReceived(ConnId From, PacketSignal Signal, Deserializer& D) override;
    void OnConnected() override;
    void OnDisconnected(const std::string& Reason) override;

private:
    bool m_kicked = false; // set when a Kick packet arrived, suppresses da duplicate GNS disconnect report
    static ClientReplicator* s_active;

    // server says "this NetId/ParentNetId/ClassName/Name now exists" —
    // either reuse an already-local top-level service (da 6 default ones
    // CreateDefaultServices already made on this side too) or spawn a
    // fresh Instance via ClassRegistry and parent it. Used by both
    // Snapshot (looped over every entry of every chunk) and InstanceAdded
    // (one at a time). Returns da resolved/created instance (nullptr if
    // dropped) so da Snapshot case can apply property values onto it
    // right after.
    //
    // ASSUMES Parent already resolves — ProcessInstanceEntry below is
    // what checks dat first and queues if it doesnt, dis function itself
    // no longer handles da "queue for retry" case, only "genuinely
    // unknown class" (dat one really is unrecoverable, no point retrying)
    InstanceRef ApplyInstanceAdded(uint32_t NetId, uint32_t ParentNetId,
                                    const std::string& ClassName, const std::string& Name);

    // shared by Snapshot (initial state), BatchedInstanceChanged and
    // single InstanceChanged (incremental updates) — same property-walk
    // + setLua call either way
    void ApplyProperty(InstanceRef Inst, const std::string& PropName, sol::object Value);

    // reads ONE property value off da stream and applies it — including
    // da InstanceRef tag-peek race handling. Lives in its own function
    // because da value bytes must be consumed in EVERY branch (unknown
    // target, pending referenced NetId, or normal apply) or da rest of
    // da packet stream misreads. Used by bof change paths
    void ApplyChangeValue(InstanceRef Inst, const std::string& PropName, Deserializer& D);

    // unified entry point for both Snapshot rows and live InstanceAdded
    // packets — tries to resolve+apply right now, queues into
    // m_pendingAdds instead of dropping if da ParentNetId just doesnt
    // exist YET (see OnClientConnected server-side — a brand new
    // connection's own Player can get broadcast an InstanceAdded for
    // itself BEFORE its own Snapshot arrives, since dose are two separate
    // sends racing each other for da SAME freshly-opened connection)
    void ProcessInstanceEntry(uint32_t NetId, uint32_t ParentNetId,
                               const std::string& ClassName, const std::string& Name,
                               std::vector<std::pair<std::string, sol::object>> Props);

    // checked/retried every Poll() (see ClientReplicator::Poll below) — resolves
    // anything whose ParentNetId has shown up since it was queued, drops
    // (with a warning, not silently) anything stuck past kPendingAddTimeoutSec
    struct PendingInstanceAdd {
        uint32_t    NetId;
        uint32_t    ParentNetId;
        std::string ClassName;
        std::string Name;
        std::vector<std::pair<std::string, sol::object>> Props;
        std::chrono::steady_clock::time_point QueuedAt;
    };
    void RetryPendingAdds();

    static constexpr double kPendingAddTimeoutSec = 60.0;
    std::vector<PendingInstanceAdd> m_pendingAdds;

    // checked/retried every Poll() — same idea as PendingInstanceAdd,
    // but for a property's VALUE instead of an instance's PARENT — see
    // PendingPropertyChange's own doc comment in da header for da full
    // "why" (Player.Character was da concrete case dis never showed up for)
    struct PendingPropertyChange {
        uint32_t    TargetNetId;     // whose property we're setting (e.g. da Player)
        std::string PropName;
        uint32_t    ReferencedNetId; // da InstanceRef value we're waiting on
        std::chrono::steady_clock::time_point QueuedAt;
    };
    void RetryPendingPropertyChanges();

    std::vector<PendingPropertyChange> m_pendingPropertyChanges;

    // NetIds dis client currently owns (via Network Ownership, see
    // Instance::SetNetworkOwner) — server tells us via
    // PacketSignal::NetworkOwnerChanged, never inferred locally.
    // Without tracking dis client-side, we'd have no way to know
    // whether a local CFrame change should get pushed to da server at all
    std::unordered_set<uint32_t> m_ownedNetIds;

    // true while ApplyProperty is busy applying a change dat CAME FROM
    // da network — Instance::OnChanged still fires during dat (it's da
    // same NotifyChanged every setter calls), and without dis flag da
    // owner-update hook below would immediately echo da server's own
    // update straight back to it as if it were a fresh local change
    bool m_applyingRemote = false;
};