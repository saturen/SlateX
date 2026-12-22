/*
    SlateX - 2026
*/
#pragma once
#include <sol/sol.hpp>
#include <memory>
#include <functional>

class LuaVM {
public:
    static LuaVM& Get();

    void Init();

    void RebindDataModelGlobals();

    sol::state& Lua() { return *m_lua; }

    std::function<void(std::string Line, std::string Where, std::string Src)> OnPrint;

private:
    LuaVM() = default;

    void RegisterMath();
    void RegisterEngineBindings();
    void RegisterHttpBindings();
    void RegisterInstanceBindings();
    void RegisterSignalBindings();
    void RegisterPlayerBindings();

    std::unique_ptr<sol::state> m_lua;
    bool m_initialized = false;
};
