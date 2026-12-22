/*
    SlateX - 2026
*/
#include "Reflection.hpp"
#include "../FemkaDM/BaseScript.hpp"
#include <iostream>

// these used to be static (internal-linkage) functions hidden inside
// Runtime/LuaVM.cpp — moved here, given real linkage, because da
// SLATE_CLASS_END macro (expanded in OTHER .cpp files, all over Engine/
// and Network/) needs to reattach dem on every class's usertype. sol2
// doesnt inherit meta_functions through sol::base_classes, every single
// derived class needs da SAME __index/__newindex reattached by hand —
// see da BindLua comment in Reflection.hpp for da whole story.

// PushInstance/InstanceIndex are da universal choke point EVERY property
// read and EVERY child-lookup fallback funnels through (InstanceIndex is
// literally da __index metamethod for every single Instance-derived
// usertype) — which makes dis da ONE place dat needs da same anchoring
// fix Signal::SetConnection/DoOnce already got, instead of scattering it
// across every individual call site dat happens to pass s.lua_state()
// down (LuaVM.cpp alone had a dozen+ of dose).
//
// da bug: a bound Lua function's `sol::this_state s` reflects WHICHEVER
// thread it was CALLED FROM — if a script reads a property or a child
// (`part.CFrame`, `workspace.SomeChild`, anyting going through here)
// from inside a Signal-fired handler (PlayerAdded, PhysicsService.
// Heartbeat, anyting), it's running as its own KakaScheduler-SPAWNED
// COROUTINE, and s.lua_state() is DAT coroutine's own lua_State*, not
// da main one. Once dat short-lived coroutine's task gets cleaned up
// (next Tick(), see KakaScheduler::Tick's remove_if), da underlying Lua
// thread becomes GC-eligible and its lua_State* memory can get freed by
// Lua itself. If da script stored da value we returned somewhere dat
// outlives da coroutine (a global, an upvalue — completely ordinary Lua
// code, not an edge case), da sol::object we built is still holding
// dat now-DANGLING lua_State* internally. Whenever Lua's GC eventually
// collects dat stored value, its destructor calls luaL_unref on da dead
// pointer -> SIGSEGV. Found dis da hard way via PhysicsService.
// Heartbeat firing 60x/sec finally hitting it reliably enough to crash.
//
// fix: same as Signal — rebuild using main_thread's L instead of
// whatever thread happened to call us.
sol::object PushInstance(const InstanceRef& Ref, lua_State* L) {
    lua_State* MainL = sol::main_thread(L, L);
    return ClassRegistry::Get().Push(Ref, MainL);
}

// see Reflection.hpp's own comment on why dis exists
static lua_State* s_mainLuaState = nullptr;
lua_State* GetMainLuaState() { return s_mainLuaState; }
void       SetMainLuaState(lua_State* L) { s_mainLuaState = L; }

sol::object InstanceIndex(Instance& self, const std::string& key, sol::this_state s) {
    // anchored ONCE here, reused for bof da property-getter path below
    // AND da child-lookup fallback — see PushInstance's comment above
    // for why dis matters. Covers EVERY property type (Vector3/CFrame/
    // Color3/InstanceRef/whatever), not just InstanceRef ones, since
    // prop->getLua ultimately builds da returned sol::object using
    // WHICHEVER L it's handed, regardless of da property's type
    lua_State* MainL = sol::main_thread(s.lua_state(), s.lua_state());

    std::string className = self.GetClassName();
    while (!className.empty()) {
        const ClassDescriptor* desc = ClassRegistry::Get().Find(className);
        if (!desc) break;
        const PropertyDescriptor* prop = desc->FindProp(key);
        if (prop && prop->getLua)
            return prop->getLua(&self, MainL);
        className = desc->baseClassName;
    }

    auto child = self.FindFirstChild(key);
    if (child) return PushInstance(child, MainL);

    return sol::lua_nil;
}

void InstanceNewIndex(Instance& self, const std::string& key, sol::object value) {
    std::string className = self.GetClassName();
    while (!className.empty()) {
        const ClassDescriptor* desc = ClassRegistry::Get().Find(className);
        if (!desc) break;
        const PropertyDescriptor* prop = desc->FindProp(key);
        if (prop && prop->setLua) {
            if (self.IsPropertyLocked(key)) {
                std::cerr << "[Reflection] Property '" << key << "' is locked on "
                          << self.GetClassName() << "\n";
                return;
            }
            // class-level, unconditional — see PropertyDescriptor::
            // serverOnly's comment. Checked SEPARATELY from
            // IsPropertyLocked above (dat's a per-instance runtime
            // opt-in lock, dis is "dis property, on dis CLASS, is
            // NEVER client-writable, full stop, no instance ever
            // gets to opt out of it")
            if (prop->serverOnly && !BaseScript::IsProcessServer()) {
                std::cerr << "[Reflection] '" << key << "' can only be set by da server, "
                          << "ignoring client-side write on " << self.GetClassName() << "\n";
                return;
            }
            prop->setLua(&self, value);
            return;
        }
        className = desc->baseClassName;
    }
    std::cerr << "[Reflection] Unknown property '" << key
              << "' on " << self.GetClassName() << "\n";
}