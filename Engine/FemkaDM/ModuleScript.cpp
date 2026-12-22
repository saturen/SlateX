/*
    SlateX - 2026
*/
#include "ModuleScript.hpp"
#include "../Scripting/KakaScheduler.hpp"
#include "../Scripting/LuaSandbox.hpp"
#include <iostream>

sol::object ModuleScript::Require(lua_State* L) {
    if (m_hasRun) return m_cachedResult;
    m_hasRun = true;

    auto& Lua = KakaScheduler::Get().GetLua();

    auto LoadResult = Lua.load(m_content, GetName(), sol::load_mode::text);
    if (!LoadResult.valid()) {
        sol::error Err = LoadResult;
        std::cerr << "[ModuleScript] Load error in '" << GetName() << "': " << Err.what() << "\n";
        m_cachedResult = sol::make_object(L, sol::lua_nil);
        return m_cachedResult;
    }

    // same env setup as KakaScheduler::SpawnCode (fallback to real
    // globals, da explicit whitelist copied in on top), always
    // ScriptLayer::Game — modules dont get Join/Core's elevated access
    // regardless of where dey live or who's requiring dem
    sol::protected_function Fn = LoadResult;
    sol::environment Env(Lua, sol::create, Lua.globals());
    sol::table SandboxEnv = LuaSandbox::CreateEnv(Lua, ScriptLayer::Game);
    for (auto& Kv : SandboxEnv)
        Env.set(Kv.first, Kv.second);
    Env["_G"] = Env;
    Env.set_on(Fn);

    // synchronous, on purpose — require() has to hand back da module's
    // return value RIGHT NOW, it cant defer to "whenever da scheduler
    // gets around to it next tick" like Spawn()/SpawnCode() do for
    // regular Script/LocalScript execution
    sol::protected_function_result Result = Fn();
    if (!Result.valid()) {
        sol::error Err = Result;
        std::cerr << "[ModuleScript] Error running '" << GetName() << "': " << Err.what() << "\n";
        m_cachedResult = sol::make_object(L, sol::lua_nil);
        return m_cachedResult;
    }

    // real Roblox convention — a module returns exactly one value
    // (usually a table). no `return` at all just caches nil, same as
    // requiring a module dat forgot to return anything would in real Roblox
    m_cachedResult = Result.return_count() > 0
        ? Result.get<sol::object>(0)
        : sol::make_object(L, sol::lua_nil);
    return m_cachedResult;
}