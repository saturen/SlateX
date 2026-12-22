/*
    SlateX - 2026
*/
#include "Player.hpp"
#include <iostream>
#include "../Reflection/Reflection.hpp"
#include "../Reflection/PropTraits.hpp"

// file-static, same deal as Instance's own NetId registry — keeps it out
// of every .o that includes Player.hpp
static std::unordered_map<uint64_t, std::weak_ptr<Player>> g_connRegistry;

void Player::SetConnId(uint64_t Id) {
    if (m_connId != 0) {
        auto It = g_connRegistry.find(m_connId);
        if (It != g_connRegistry.end()) g_connRegistry.erase(It);
    }

    m_connId = Id;

    if (Id != 0)
        g_connRegistry[Id] = std::static_pointer_cast<Player>(shared_from_this());
}

std::shared_ptr<Player> Player::FindByConnId(uint64_t Id) {
    auto It = g_connRegistry.find(Id);
    if (It == g_connRegistry.end()) return nullptr;
    return It->second.lock();
}

static Player::KickHandler g_kickHandler;

void Player::SetKickHandler(KickHandler H) {
    g_kickHandler = std::move(H);
}

void Player::Kick(const std::string& Reason) {
    if (!g_kickHandler) {
        std::cerr << "[Player] Kick() called but dis isnt a server, ignoring\n";
        return;
    }
    if (m_connId == 0) {
        std::cerr << "[Player] Kick() called on a Player wif no connection, ignoring\n";
        return;
    }
    g_kickHandler(m_connId, Reason);
}

// file-static, mirrors Players.LocalPlayer — see dis pair's comment
// in Player.hpp for why it exists at all instead of just reading
// Players directly
static std::weak_ptr<Player> g_localPlayerMirror;

std::shared_ptr<Player> Player::GetLocalPlayer() {
    return g_localPlayerMirror.lock();
}

void Player::SetLocalPlayerMirror(std::shared_ptr<Player> P) {
    g_localPlayerMirror = P;
}

// Character — da one real Reflection property Player has (see
// Player.hpp's GetCharacter/SetCharacter). SERVERONLY, not a plain
// SLATE_PROP — see PropertyDescriptor::serverOnly's comment.
//
// NOT using SLATE_CLASS_BEGIN/END here (unlike before) — dat macro's
// generated new_usertype only wires up index/new_index for da generic
// Reflection chain (fine for "Character", a typed InstanceRef prop),
// it has no slot for a native Signal member. CharacterAdded HAS to go
// in as a genuine constructor arg of new_usertype itself (same as
// GuiButton's Activated / Humanoid's Died) — bolting sol::property
// onto da usertype table AFTER da fact (which LuaVM.cpp used to try,
// see its own git history) just stores da raw getter function as a
// plain value instead of wiring real member semantics, so
// `player.CharacterAdded` came back as "a function value" instead of
// a Signal, and `:SetConnection` on dat blew up
static bool __slate_register_Player = [] {
    ClassDescriptor Desc;
    Desc.className = "Player";
    Desc.baseClassName = "Instance";
    Desc.members.push_back(MakeProperty<Player>("Character", &Player::GetCharacter, &Player::SetCharacter, true, true));
    Desc.luaCreatable = false;   // lua-only restriction, C++ factory stays
    ClassRegistry::Get().Register(std::move(Desc));

    ClassRegistry::Get().RegisterFactory("Player",
        [] { return std::make_shared<Player>(); });

    ClassRegistry::Get().RegisterPush("Player", [](InstanceRef ref, sol::state_view L) -> sol::object {
        return sol::make_object(L, std::static_pointer_cast<Player>(ref));
    });
    ClassRegistry::Get().RegisterBindLua("Player", [](sol::state& Lua) {
        Lua.new_usertype<Player>("Player",
            sol::no_constructor,
            sol::base_classes, sol::bases<Instance>(),
            sol::meta_function::index,     InstanceIndex,
            sol::meta_function::new_index, InstanceNewIndex,

            // matches real Roblox's Player.CharacterAdded(character) —
            // see SetCharacter's own comment in Player.hpp for why dis
            // one actually hands ya da Model. HAS to be wrapped in
            // sol::property wif an explicit lambda, same as GuiButton's
            // Activated/MouseButton1Click — a bare member-pointer
            // (&Player::CharacterAdded, no sol::property wrapper) is
            // what I tried first, and it silently bound as somethin
            // dat came back "a function value" from Lua instead of a
            // proper Signal, no compile-time warning about it at all
            "CharacterAdded", sol::property([](Player& self) -> Signal& { return self.CharacterAdded; }),

            // plr:Kick("reason") — reason is optional
            "Kick", [](Player& self, sol::optional<std::string> Reason) {
                self.Kick(Reason.value_or("ok"));
            }
        );
    });
    return true;
}();