/*
    SlateX - 2026
*/
#include "Signal.hpp"
#include "../../Engine/Scripting/KakaScheduler.hpp"
#include <algorithm>

uint64_t Signal::SetConnection(sol::function fn) {
    // ANCHOR to da main thread, not whatever coroutine called us — fn
    // gets created from a script running as a KakaScheduler-spawned
    // coroutine (sol::thread), and dat thread's lua_State* can get
    // garbage collected once da script function returns, EVEN doh dis
    // sol::function still "points" at da same registry slot. Da next
    // time we Fire() and try to push/copy fn using its OWN stored
    // lua_State*, dat pointer is dangling -> segfault inside Lua's own
    // lua_checkstack. Rewrapping with sol::main_thread's L, same
    // registry index, sidesteps da whole thing — same fix gen2 did via
    // SetMainState on its NetworkEvent wrappers, just inlined here so
    // EVERY Signal user gets it for free instead of remembering to call
    // it demselves.
    lua_State* MainL = sol::main_thread(fn.lua_state(), fn.lua_state());
    sol::function Anchored(MainL, sol::ref_index(fn.registry_index()));

    uint64_t id = m_nextConnId++;
    m_connections.push_back({ id, Anchored, false });
    return id;
}

uint64_t Signal::DoOnce(sol::function fn) {
    lua_State* MainL = sol::main_thread(fn.lua_state(), fn.lua_state());
    sol::function Anchored(MainL, sol::ref_index(fn.registry_index()));

    uint64_t id = m_nextConnId++;
    m_connections.push_back({ id, Anchored, true });
    return id;
}

void Signal::RemoveConnection(uint64_t connId) {
    m_connections.erase(
        std::remove_if(m_connections.begin(), m_connections.end(),
            [&](const ConnEntry& C) { return C.id == connId; }),
        m_connections.end()
    );
}

void Signal::Wait() {
    uint64_t id = KakaScheduler::Get().SuspendCurrentTask();
    m_waiters.push_back(id);
}

void Signal::Fire(const std::vector<sol::object>& Args) {
    std::vector<uint64_t> toRemove;

    for (auto& C : m_connections) {
        // each connection runs as its own task — one slow/erroring handler
        // never blocks the others, same model as Roblox's RBXScriptSignal
        KakaScheduler::Get().SpawnWithArgs(C.fn, Args, "SignalConnection", ScriptLayer::Game);

        if (C.once) toRemove.push_back(C.id);
    }
    for (auto id : toRemove) RemoveConnection(id);

    for (auto id : m_waiters)
        KakaScheduler::Get().FulfillRequest(id, Args);
    m_waiters.clear();
}