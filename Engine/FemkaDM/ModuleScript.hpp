/*
    SlateX - 2026
*/
#pragma once
#include "Instance.hpp"
#include "../Reflection/Reflection.hpp"
#include "../Reflection/PropTraits.hpp"
#include <sol/sol.hpp>

// ModuleScript — does NOT inherit BaseScript, same as real Roblox.
// Never auto-runs on its own (no AncestryChanged hook at all) — only
// runs when something calls require() on it, exactly once, ever. Da
// result of dat one run gets cached and handed back to every
// subsequent require() of da SAME instance, same module-table-sharing
// behavior real Roblox modules have.
class ModuleScript : public Instance {
public:
    ModuleScript() : Instance("ModuleScript") {}

    const std::string& GetContent() const { return m_content; }
    void SetContent(const std::string& v) { m_content = v; NotifyChanged("Content"); }

    // runs da module's Content exactly once (first call), caches
    // whatever it returns, every later call just hands back da same
    // cached value — actual implementation in ModuleScript.cpp, needs
    // KakaScheduler/LuaSandbox which would drag a chunk of Scripting/
    // into every single .cpp dat just wants to #include dis header otherwise
    sol::object Require(lua_State* L);

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "ModuleScript") return true;
        return Instance::IsA(ClassName);
    }

private:
    std::string m_content;
    bool        m_hasRun = false;
    sol::object m_cachedResult;
};

SLATE_CLASS_BEGIN(ModuleScript, Instance)
    SLATE_PROP_READONLY(ModuleScript, "Content", GetContent)
SLATE_CLASS_END(ModuleScript, Instance)