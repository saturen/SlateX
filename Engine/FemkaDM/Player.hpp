/*
    SlateX - 2026
*/
#pragma once
#include "Instance.hpp"
#include "PlayerGui.hpp"
#include "PlayerScripts.hpp"
#include "StarterGui.hpp"
#include "BaseScript.hpp"
#include "DataModel.hpp"
#include "../Reflection/Reflection.hpp"
#include <unordered_map>
#include <functional>
#include <string>

// Player — one connected client. Server creates one of these per connection
// (see ServerReplicator::OnClientConnected) and parents it under
// game.Players; replicates like any other Instance from there.
//
// m_connId is da only server-only-meaningful bit here — it's how
// NetworkEvent::DispatchFire/DispatchInvokeRequest figure out WHICH Player
// fired something (used to be a raw ConnId number passed straight to Lua,
// see da old comment in NetworkEvent.cpp — this finally closes dat gap).
//
// Plain uint64_t instead of Network's ConnId typedef on purpose — Engine
// aint allowed to depend on Network (same reason Engine.cpp lives in
// Runtime, see Runtime/Engine.hpp), they're da same underlying type anyway.
class Player : public Instance {
public:
    Player() : Instance("Player") {
        // PlayerGui + PlayerScripts auto-insertion — CLIENT-SIDE ONLY,
        // on purpose. If bof sides created dese, da server's would get
        // broadcast down as a normal replicated child (ServerReplicator
        // walks EVERY child of a watched Instance, not just da 6
        // top-level services) while da client's OWN AncestryChanged
        // hook ALSO fires for its own locally-constructed Player object
        // (same class, same constructor, regardless of which side made
        // it) — dat's two of each under da same Player, one local, one
        // replicated-duplicate. Real Roblox doesnt replicate PlayerGui/
        // Backpack/PlayerScripts as normal Instance-tree content
        // either, dey're side-local constructs — matching dat here by
        // simply never creating dem server-side at all
        AncestryChanged = [this](InstanceRef Self, InstanceRef NewParent) {
            if (!NewParent) return;
            if (m_playerGuiCreated) return;
            if (BaseScript::IsProcessServer()) return;
            m_playerGuiCreated = true;

            auto Gui = std::make_shared<PlayerGui>();
            Gui->SetName("PlayerGui");
            Gui->SetParent(Self);

            // still nobody actually cloning StarterPlayerScripts INTO
            // dis yet (dat's da real next step) — for now it's just an
            // empty container to parent LocalScripts/PlayerModule under
            // manually, replacing CoreGuiService::AddCore's Core-layer
            // loading for anyting dat's genuinely game control logic,
            // not engine logic
            auto Scripts = std::make_shared<PlayerScripts>();
            Scripts->SetName("PlayerScripts");
            Scripts->SetParent(Self);
        };
    }

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "Player") return true;
        return Instance::IsA(ClassName);
    }

    // Player:Kick(reason) — SERVER-side only. Engine aint allowed to
    // depend on Network, so da actual "send Kick packet + close da
    // connection" lives behind dis hook, which ServerReplicator::Start
    // installs. On da client (no hook) Kick() just warns and does nuffin.
    // da kick itself is deferred to da next ServerReplicator::Poll, so
    // calling dis from inside a Lua handler never tears da Player down
    // underneath da running script
    using KickHandler = std::function<void(uint64_t ConnId, const std::string& Reason)>;
    static void SetKickHandler(KickHandler H);
    void Kick(const std::string& Reason);

    uint64_t GetConnId() const { return m_connId; }
    void     SetConnId(uint64_t Id);

    // server-side only — finds da Player for a given connection, or
    // nullptr if nobody's hooked one up yet (or it already disconnected)
    static std::shared_ptr<Player> FindByConnId(uint64_t Id);

    // client-side "who am I" mirror — real source of truth is
    // Players.LocalPlayer (Network/Shared/Players.hpp), which Engine
    // aint allowed to depend on (same reason Signal/NetworkEvent live
    // in Network, not here). Players::SetLocalPlayer mirrors into dis
    // static whenever it's called (see Players.hpp), so Engine-side
    // code dat needs to know "am I looking at my own stuff" — like
    // PhysicsService deciding which parts it owns for simulation — can
    // ask HERE instead of reaching into Network. Never set directly
    // from anywhere except Players::SetLocalPlayer
    static std::shared_ptr<Player> GetLocalPlayer();
    static void SetLocalPlayerMirror(std::shared_ptr<Player> P);

    // da Model dis player is currently controlling — SERVER-ONLY
    // writable (see SLATE_PROP_SERVERONLY in Player.cpp), same
    // reasoning as NetworkOwner: a client spoofing its OWN .Character
    // to point at anyting it wants (someone ELSE's rig, a completely
    // unrelated part, whatever) would be a real exploit vector.
    // Clients still READ it normally (dis IS a regular replicated
    // property, just write-guarded) — Join.php scripts do
    // `LocalPlayer.Character` to find deir own rig once da server
    // assigns it, same idea as real Roblox's Player.Character
    InstanceRef GetCharacter() const { return m_character; }
    void        SetCharacter(InstanceRef v) {
        m_character = v;
        NotifyChanged("Character");

        // matches real Roblox's Player.CharacterAdded(character) — DOES
        // hand ya da Model directly, unlike da generic PropertyChanged
        // signal (see its own comment in Instance.hpp for why DAT one
        // fires wif no args). CharacterAdded's whole established
        // contract IS da payload, so it's worth reaching for
        // GetMainLuaState() here instead of just shrugging and firing
        // empty — script expects `function(Char) end`, not "go read
        // .Character yourself"
        if (v) {
            if (lua_State* L = GetMainLuaState())
                CharacterAdded.Fire({ PushInstance(v, L) });
        }
    }

    // fires right after .Character gets assigned to a non-nil Model —
    // see SetCharacter's own comment for why dis ones passes da value
    // instead of following PropertyChanged's no-args contract
    Signal CharacterAdded;

private:
    uint64_t m_connId          = 0;
    bool     m_playerGuiCreated = false;
    InstanceRef m_character;
};