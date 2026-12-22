/*
    SlateX - 2026
*/
#pragma once
#include <string>
#include <functional>
#include <unordered_map>
#include <vector>
#include <sol/sol.hpp>
#include <magic_enum/magic_enum.hpp>

// Same deferred-bind registry as CTypeRegistry, but for C++ enums
// exposed to Lua as `Enum.LuaName.Enumerator` int constants.
// Values are plain ints (enum-backed props are stored as int via
// PropTraits<int>), so `part.Prop = Enum.Foo.Bar` just works.
class EnumRegistry {
public:
    static EnumRegistry& Get() { static EnumRegistry r; return r; }

    using BindLuaFn = std::function<void(sol::state&)>;

    // dedup guard — SLATE_ENUM statics live in headers, internal linkage,
    // one init per TU otherwise
    void RegisterBindLua(const std::string& LuaName, BindLuaFn f) {
        if (m_bindLuaFns.count(LuaName)) return;
        m_bindOrder.push_back(LuaName);
        m_bindLuaFns[LuaName] = std::move(f);
    }

    void BindAll(sol::state& Lua) {
        sol::table EnumTable = Lua["Enum"].get_or_create<sol::table>();
        for (auto& Name : m_bindOrder) {
            auto It = m_bindLuaFns.find(Name);
            if (It != m_bindLuaFns.end()) It->second(Lua);
        }
        Lua["Enum"] = EnumTable;
    }

private:
    std::vector<std::string>                   m_bindOrder;
    std::unordered_map<std::string, BindLuaFn> m_bindLuaFns;
};

// SLATE_ENUM("LuaName", EnumType) — magic_enum walks the value range,
// so enumerators added to the enum later show up automatically.
// Put right below the enum's definition.
//
// __LINE__ instead of ##EnumType in the static's name — `::` in a
// qualified type (BaseScript::RunContextType) can't be token-pasted.
#define SLATE_ENUM_IMPL(LuaName, EnumType, Counter)                         \
    static bool __slate_enum_register_##Counter = [] {                      \
        EnumRegistry::Get().RegisterBindLua(LuaName, [](sol::state& Lua) {  \
            sol::table Tbl = Lua["Enum"].get_or_create<sol::table>()        \
                                 [LuaName].get_or_create<sol::table>();     \
            for (auto& [Value, Name] : magic_enum::enum_entries<EnumType>())\
                Tbl[std::string(Name)] = static_cast<int>(Value);           \
        });                                                                 \
        return true;                                                        \
    }();
#define SLATE_ENUM_EXPAND(LuaName, EnumType, Counter) \
    SLATE_ENUM_IMPL(LuaName, EnumType, Counter)
#define SLATE_ENUM(LuaName, EnumType) \
    SLATE_ENUM_EXPAND(LuaName, EnumType, __COUNTER__)
