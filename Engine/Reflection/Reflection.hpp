/*
    SlateX - 2026
*/
#pragma once
#include <string>
#include <vector>
#include <functional>
#include <unordered_map>
#include <type_traits>
#include <sol/sol.hpp>
#include "../FemkaDM/Instance.hpp"

// Reflection — property description system for classes.
// Macros same shape as gen2 (PropertyDescriptor), but generates
// serialize/deserialize/getLua/setLua via a template on da type,
// instead of hand-written lambdas in every single block.

enum class PropType : uint32_t {
    Bool, Int, Float, Double, String, Vector3, CFrame, Color3, InstanceRef_,
    Vector2, UDim, UDim2, PhysicalProperties_
};

struct PropertyDescriptor {
    std::string name;
    PropType    type;
    bool        replicated = true;

    // dis property can only ever be WRITTEN from Lua running on da
    // server process — a CLIENT script writing it (eider via direct
    // .Prop = value assignment OR any native bound method dat ends up
    // calling da same C++ setter, see NetworkOwner/SetNetworkOwner's
    // own separate guard in LuaVM.cpp) gets silently rejected, see
    // InstanceNewIndex. Reads/replication are unaffected — clients
    // still SEE da current value normally, dey just cant CHANGE it
    // demselves. Introduced for Player.Character and Instance.
    // NetworkOwner — bof are architecturally server-authoritative,
    // never someting a client should be able to spoof/reassign for
    // itself, regardless of what a (possibly malicious or just buggy)
    // client script tries to do
    bool        serverOnly = false;

    std::function<sol::object(Instance*, lua_State*)>  getLua;
    std::function<void(Instance*, sol::object)>        setLua;
    std::function<std::string(Instance*)>              serialize;
    std::function<void(Instance*, const std::string&)> deserialize;
};

struct ClassDescriptor {
    std::string                     className;
    std::string                     baseClassName;
    // false = Instance.new returns nil + picker hides it; C++ Create still works
    bool                            luaCreatable = true;
    std::vector<PropertyDescriptor> members;

    const PropertyDescriptor* FindProp(const std::string& Name) const {
        for (auto& p : members)
            if (p.name == Name) return &p;
        return nullptr;
    }
};

// __index/__newindex shared by EVERY Instance subclass — reflection
// properties first (CFrame/Size/Anchored etc), then children by name
// (FindFirstChild). Defined in Reflection.cpp (real linkage, not static)
// because SLATE_CLASS_END expands in dozens of different .cpp files and
// every single one needs to reattach da SAME pair — sol2 doesnt inherit
// meta_functions through sol::base_classes, ever, no exceptions.
sol::object InstanceIndex(Instance& self, const std::string& key, sol::this_state s);
void        InstanceNewIndex(Instance& self, const std::string& key, sol::object value);

// every InstanceRef crossing into Lua MUST go through dis, not a raw
// sol2 return-by-InstanceRef — see ClassRegistry::Push's comment below
sol::object PushInstance(const InstanceRef& Ref, lua_State* L);

// static bridge, same pattern as BaseScript::IsProcessServer (see its
// own comment) — set ONCE by LuaVM::Init() (Runtime), read from
// Engine-side code dat needs to push somethin to Lua from a plain C++
// call site wif no sol::this_state anywhere nearby (a native setter
// called from arbitrary engine code, not necessarily via da Lua call
// chain). Player::SetCharacter (CharacterAdded) is da first consumer —
// see its own comment in Player.hpp for why dis exists at all instead
// of just doing what PropertyChanged does (fire wif no args)
lua_State* GetMainLuaState();
void       SetMainLuaState(lua_State* L);

class ClassRegistry {
public:
    static ClassRegistry& Get() { static ClassRegistry r; return r; }

    void Register(ClassDescriptor desc) {
        m_classes[desc.className] = std::move(desc);
    }
    const ClassDescriptor* Find(const std::string& Name) const {
        auto it = m_classes.find(Name);
        return it != m_classes.end() ? &it->second : nullptr;
    }

    using Factory = std::function<InstanceRef()>;
    void RegisterFactory(const std::string& Name, Factory f) { m_factories[Name] = std::move(f); }
    InstanceRef Create(const std::string& Name) const {
        auto it = m_factories.find(Name);
        return it != m_factories.end() ? it->second() : nullptr;
    }

    // CreatableClassNames — sorted names da picker may offer: factory present
    // AND luaCreatable, so lua-noncreatable classes stay hidden but loadable
    std::vector<std::string> CreatableClassNames() const {
        std::vector<std::string> Names;
        Names.reserve(m_factories.size());
        for (const auto& F : m_factories) {
            auto It = m_classes.find(F.first);
            if (It != m_classes.end() && !It->second.luaCreatable) continue;
            Names.push_back(F.first);
        }
        std::sort(Names.begin(), Names.end());
        return Names;
    }

    // PushToLua — converts InstanceRef (shared_ptr<Instance>) into a
    // sol::object with da REAL dynamic type (NetworkEvent, BasePart,
    // ...), not da static Instance.
    //
    // Why dis matters: sol2 binds a Lua object to da STATIC type of da
    // shared_ptr it was handed, not da dynamic type via RTTI — even
    // doh bof Instance and NetworkEvent are registered as usertypes
    // with sol::base_classes/sol::bases<>. Any class dat has its own
    // NATIVE sol2 members (methods/properties declared directly in
    // new_usertype<T>, not via Reflection::PropertyDescriptor) becomes
    // invisible from Lua if da object arrives as a generic InstanceRef —
    // dis is exactly what happened to NetworkEvent.Type/.Fired/:Fire()
    // (see SLATE_CLASS_END and ClassRegistry::Create — Instance.new()
    // used to return da InstanceRef directly, sol2 converted it as
    // plain Instance).
    //
    // Properties dat go through Reflection (CFrame/Size/Anchored on
    // BasePart) dont have dis problem — InstanceIndex/InstanceNewIndex
    // resolve dem by hand via GetClassName() (a normal C++ virtual
    // call), completely bypassing sol2's type system.
    using PushFn = std::function<sol::object(InstanceRef, sol::state_view)>;
    void RegisterPush(const std::string& Name, PushFn f) { m_pushFns[Name] = std::move(f); }

    // IDENTITY CACHE — lives in da Lua REGISTRY (shared across every
    // coroutine thread of da SAME Lua universe, since dey all share
    // one registry), not a C++-side map — dis way it's naturally
    // scoped to whichever Lua state is asking, and never dangles if a
    // Lua state gets torn down. Weak-VALUES table (__mode="v") so
    // merely existing in dis cache never keeps an Instance's Lua
    // wrapper alive on its own — once nothing else references it, it
    // still gets collected normally, and da NEXT Push() for dat same
    // key just creates a fresh wrapper again, no leak.
    //
    // Keyed by NetId when replicated (stable, shared across da whole
    // network), or by da raw Instance pointer (tagged wif a high bit
    // so it can never collide wif a NetId, which only ever uses da
    // low 32 bits) for NetId==0 (local-only, unreplicated) instances —
    // eider way, da SAME underlying Instance always resolves to da
    // SAME Lua object identity, no matter how many times or from
    // where it gets pushed.
    static constexpr const char* kIdentityCacheKey = "SlateX_InstanceIdentityCache";

    sol::table GetIdentityCache(sol::state_view L) const {
        sol::table Registry = L.registry();
        sol::object Existing = Registry.raw_get_or<sol::object>(kIdentityCacheKey, sol::lua_nil);
        if (Existing.valid() && Existing != sol::lua_nil && Existing.is<sol::table>())
            return Existing.as<sol::table>();

        sol::table Cache = L.create_table();
        sol::table Meta = L.create_table();
        Meta["__mode"] = "v";
        Cache[sol::metatable_key] = Meta;
        Registry[kIdentityCacheKey] = Cache;
        return Cache;
    }

    // Returns Ref as a sol::object of da correct dynamic type, if a
    // PushFn is registered for its class (via SLATE_CLASS_END or by
    // hand, see NetworkEvent.cpp). If not — falls back to a normal
    // push as Instance (safe for classes with no native sol2 members
    // of deir own).
    //
    // MUST return da SAME Lua object every time for da SAME Instance —
    // widout da identity cache below, every call created a BRAND NEW
    // userdata wrapping da instance, and Lua tables/`==` compare
    // userdata by RAW IDENTITY, not by which C++ object dey wrap.
    // Found da hard way: a PlayerList core script stored
    // EntryLabels[Player] = Label when PlayerAdded fired (one pushed
    // object), den later looked up EntryLabels[Player] when
    // PlayerRemoving fired for da SAME Player (a SEPARATELY pushed
    // object) — two "different" Lua values as far as da table was
    // concerned, lookup silently missed, entry never cleaned up
    sol::object Push(const InstanceRef& Ref, sol::state_view L) const {
        if (!Ref) return sol::lua_nil;

        uint64_t NetId = Ref->GetNetId();
        uint64_t Key = NetId != 0 ? NetId : (reinterpret_cast<uint64_t>(Ref.get()) | (uint64_t(1) << 62));

        sol::table Cache = GetIdentityCache(L);
        sol::object Existing = Cache.raw_get_or<sol::object>(Key, sol::lua_nil);
        if (Existing.valid() && Existing != sol::lua_nil) return Existing;

        auto it = m_pushFns.find(Ref->GetClassName());
        sol::object Result = (it != m_pushFns.end()) ? it->second(Ref, L) : sol::make_object(L, Ref);

        Cache[Key] = Result;
        return Result;
    }

    // BindLua — actually calls new_usertype<T>(...) for da class, once a
    // real sol::state exists. Cant happen at static-init time (LuaVM::Init
    // hasnt run yet, there's no sol::state to register into), so it's
    // deferred to here and triggered explicitly by BindAllToLua below.
    //
    // SLATE_CLASS_BEGIN/END auto-generates a DEFAULT one for da common case
    // (no native sol2 members of its own, just Reflection properties) —
    // see da macro below. Classes WITH native members (NetworkEvent,
    // Players — Signal references, Fire/Invoke methods) override dis with
    // their own via RegisterBindLua, called from their own .cpp, same as
    // PushFn already works.
    using BindLuaFn = std::function<void(sol::state&)>;
    void RegisterBindLua(const std::string& Name, BindLuaFn f) { m_bindLuaFns[Name] = std::move(f); }

    // calls every registered class's BindLua exactly once, base classes
    // before derived ones — sol2's bases<>() needs da base usertype to
    // already exist, and dis is da ONLY thing dat enforces dat correctly
    // instead of relying on manually getting da order right in LuaVM.cpp
    // (which is exactly how Player/BasePart/PVInstance/Players ended up
    // silently missing their usertype entirely — too easy to forget).
    //
    // "Instance" itself isnt in here — it's da hardcoded root, bound
    // directly in LuaVM.cpp before dis ever runs, since it has real native
    // methods (FindFirstChild/GetChildren/Destroy/...) dat arent
    // Reflection properties and arent auto-generatable by da macro.
    void BindAllToLua(sol::state& Lua) {
        std::unordered_map<std::string, bool> Bound;
        std::function<void(const std::string&)> BindOne = [&](const std::string& Name) {
            if (Bound[Name]) return;
            auto It = m_bindLuaFns.find(Name);
            if (It == m_bindLuaFns.end()) return;
            auto DescIt = m_classes.find(Name);
            if (DescIt != m_classes.end() && !DescIt->second.baseClassName.empty())
                BindOne(DescIt->second.baseClassName);
            It->second(Lua);

            // apply native members (Signals etc) from this class AND all ancestors
            // onto the derived type — sol2 doesnt inherit native members through
            // sol::base_classes, so SLATE_SIGNAL registers on da base but we
            // re-apply dem here onto every derived usertype too
            std::string WalkClass = Name;
            while (!WalkClass.empty()) {
                for (auto& NativeFn : GetNativeMembers(WalkClass))
                    NativeFn(Lua, Name);
                auto DescIt2 = m_classes.find(WalkClass);
                if (DescIt2 == m_classes.end()) break;
                WalkClass = DescIt2->second.baseClassName;
            }

            Bound[Name] = true;
        };
        for (auto& [Name, Fn] : m_bindLuaFns) BindOne(Name);
    }

    using NativeMemberFn = std::function<void(sol::state&, const std::string&)>;
    void RegisterNativeMember(const std::string& ClassName, NativeMemberFn f) {
        m_nativeMembers[ClassName].push_back(std::move(f));
    }
    const std::vector<NativeMemberFn>& GetNativeMembers(const std::string& Name) const {
        static std::vector<NativeMemberFn> empty;
        auto it = m_nativeMembers.find(Name);
        return it != m_nativeMembers.end() ? it->second : empty;
    }


private:
    std::unordered_map<std::string, ClassDescriptor> m_classes;
    std::unordered_map<std::string, Factory>         m_factories;
    std::unordered_map<std::string, PushFn>          m_pushFns;
    std::unordered_map<std::string, BindLuaFn>       m_bindLuaFns;
    std::unordered_map<std::string, std::vector<NativeMemberFn>> m_nativeMembers;
};

// ---------------------------------------------------------
// Forward-declaration — real implementation lives in PropTraits.hpp.
// Without it da compiler has no idea PropTraits is a template, and
// PropTraits<T>::kType below wouldnt even parse as a template-id
// (da classic two-phase name lookup trap in templates).
// ---------------------------------------------------------
template<typename T>
struct PropTraits;

// ---------------------------------------------------------
// type safe helper — generates lua get/set + serialize by T.
// Requires specialization of PropTraits<T> (ex. PropTraits.hpp):
//   PropTraits<T>::kType, ToLua(T, L), FromLua(sol::object),
//   Serialize(T), Deserialize(string)
// ---------------------------------------------------------
template<typename Class, typename GT, typename ST = GT>
PropertyDescriptor MakeProperty(
    const std::string& name,
    GT (Class::*getter)() const,
    void (Class::*setter)(ST),
    bool replicated = true,
    bool serverOnly = false)
{
    // GT and ST get deduced SEPARATELY now — a getter returning
    // `const std::string&` and a setter taking `std::string` by value
    // (totally normal, da setter wants its own copy) used to fail
    // outright: da old single-T signature forced bof da getter AND
    // setter to literally agree on T, so dat combo gave "conflicting
    // types deduced for parameter T" and refused to compile at all,
    // not just a wrong PropTraits lookup. Static-asserting dey at
    // least AGREE on da underlying value type (just possibly cv/ref-
    // qualified differently) catches genuine mismatches early instead
    // of some confusing PropTraits<T> incomplete-type error later
    using DT = std::decay_t<GT>;
    static_assert(std::is_same_v<std::decay_t<GT>, std::decay_t<ST>>,
        "MakeProperty: getter and setter must agree on da underlying value type");

    PropertyDescriptor p;
    p.name       = name;
    p.type       = PropTraits<DT>::kType;
    p.replicated = replicated;
    p.serverOnly = serverOnly;

    p.getLua = [getter](Instance* i, lua_State* L) -> sol::object {
        return PropTraits<DT>::ToLua((static_cast<Class*>(i)->*getter)(), L);
    };
    p.setLua = [setter](Instance* i, sol::object v) {
        if (auto val = PropTraits<DT>::FromLua(v))
            (static_cast<Class*>(i)->*setter)(*val);
    };
    if (replicated) {
        p.serialize = [getter](Instance* i) {
            return PropTraits<DT>::Serialize((static_cast<Class*>(i)->*getter)());
        };
        p.deserialize = [setter](Instance* i, const std::string& data) {
            (static_cast<Class*>(i)->*setter)(PropTraits<DT>::Deserialize(data));
        };
    }
    return p;
}

// read-only from Lua side — getLua/serialize exist, setLua/deserialize
// dont. InstanceNewIndex's chain-walk checks `prop && prop->setLua`
// before calling anything, so leaving setLua null means a Lua-side
// assignment just falls through (keeps walking da base chain, ends up
// as "Unknown property" — not da clearest message, but it DOES refuse
// da write, which is da point). C++ still sets da value directly
// through da class's own setter method, dis macro just never exposes
// dat setter to Lua at all.
template<typename Class, typename T>
PropertyDescriptor MakeReadOnlyProperty(
    const std::string& name,
    T (Class::*getter)() const,
    bool replicated = true)
{
    using DT = std::decay_t<T>; // same reason as MakeProperty above

    PropertyDescriptor p;
    p.name       = name;
    p.type       = PropTraits<DT>::kType;
    p.replicated = replicated;

    p.getLua = [getter](Instance* i, lua_State* L) -> sol::object {
        return PropTraits<DT>::ToLua((static_cast<Class*>(i)->*getter)(), L);
    };
    if (replicated) {
        p.serialize = [getter](Instance* i) {
            return PropTraits<DT>::Serialize((static_cast<Class*>(i)->*getter)());
        };
    }
    // setLua/deserialize intentionally left null
    return p;
}

// ---------------------------------------------------------
// macrosses
//
// BaseType is now a real C++ type token (Instance, PVInstance, ...), not
// a quoted string — needed so da auto-generated BindLua below can write
// sol::bases<BaseType>(). #BaseType still stringifies it for da runtime
// className chain-walk (InstanceIndex/InstanceNewIndex), same as before.
// ---------------------------------------------------------
#define SLATE_CLASS_BEGIN(ClassType, BaseType)                  \
    static bool __slate_register_##ClassType = [] {             \
        ClassDescriptor __desc;                                 \
        __desc.className     = #ClassType;                      \
        __desc.baseClassName = #BaseType;

#define SLATE_PROP(ClassType, Name, Getter, Setter)              \
        __desc.members.push_back(                                \
            MakeProperty<ClassType>(Name, &ClassType::Getter, &ClassType::Setter));

#define SLATE_PROP_NOREP(ClassType, Name, Getter, Setter)         \
        __desc.members.push_back(                                 \
            MakeProperty<ClassType>(Name, &ClassType::Getter, &ClassType::Setter, false));

// still replicated (clients need to be able to READ it normally —
// see PropertyDescriptor::serverOnly's comment), just rejected if a
// CLIENT script tries to WRITE it. Player.Character/Instance.
// NetworkOwner both use dis — server-authoritative state dat a client
// should never be able to spoof/reassign for itself
#define SLATE_PROP_SERVERONLY(ClassType, Name, Getter, Setter)     \
        __desc.members.push_back(                                  \
            MakeProperty<ClassType>(Name, &ClassType::Getter, &ClassType::Setter, true, true));

// read-only from Lua, still replicated (server's C++ value broadcasts
// down, client just cant write it back) — see Script/LocalScript.Content
#define SLATE_PROP_READONLY(ClassType, Name, Getter)               \
        __desc.members.push_back(                                   \
            MakeReadOnlyProperty<ClassType>(Name, &ClassType::Getter));

// common case: no native sol2 members of its own (Player, BasePart, ...) —
// just Reflection properties, gets a fully auto-generated usertype.
// Classes WITH native members (NetworkEvent, Players — Signal refs,
// Fire/Invoke methods) dont use dis at all, dey call RegisterBindLua
// demselves from their own .cpp with a custom one, see NetworkEvent.cpp.
//
// IMPORTANT: BaseType here is also da REST of da ancestor chain, not
// just da immediate parent — sol2's sol::bases<>() does NOT chain
// transitively across separately-registered new_usertype<> calls. If
// ClassType is more than one level deep (Part -> BasePart -> PVInstance
// -> Instance), you gotta list EVERY ancestor: SLATE_CLASS_END(Part,
// BasePart, PVInstance, Instance), not just SLATE_CLASS_END(Part,
// BasePart). Found dis da hard way — Part.Size = ... blew up with a
// "does not properly reflect da desired type" error from sol2, because
// bases<BasePart>() alone has no idea Instance exists two hops further
#define SLATE_CLASS_END(ClassType, BaseType, ...)                          \
        ClassRegistry::Get().Register(std::move(__desc));                  \
        ClassRegistry::Get().RegisterFactory(#ClassType,                   \
            [] { return std::make_shared<ClassType>(); });                 \
        ClassRegistry::Get().RegisterPush(#ClassType,                      \
            [](InstanceRef ref, sol::state_view L) -> sol::object {         \
                return sol::make_object(L,                                  \
                    std::static_pointer_cast<ClassType>(ref));              \
            });                                                             \
        ClassRegistry::Get().RegisterBindLua(#ClassType,                    \
            [](sol::state& Lua) {                                            \
                Lua.new_usertype<ClassType>(#ClassType,                      \
                    sol::no_constructor,                                     \
                    sol::base_classes, sol::bases<BaseType, ##__VA_ARGS__>(),\
                    sol::meta_function::index,     InstanceIndex,            \
                    sol::meta_function::new_index, InstanceNewIndex          \
                );                                                           \
            });                                                              \
        return true;                                                        \
    }();

// non-creatable FROM LUA only — Instance.new(ClassName) returns nil and da
// Insert Object picker hides it, but da C++ factory stays registered so
// place loaders/Clone/startup construct real typed objects. REPLACES
// SLATE_CLASS_END on lua-only-creatable classes
#define SLATE_NON_CREATABLE(ClassType, BaseType, ...)                      \
        __desc.luaCreatable = false;                                       \
        ClassRegistry::Get().Register(std::move(__desc));                  \
        ClassRegistry::Get().RegisterFactory(#ClassType,                   \
            [] { return std::make_shared<ClassType>(); });                 \
        ClassRegistry::Get().RegisterPush(#ClassType,                      \
            [](InstanceRef ref, sol::state_view L) -> sol::object {         \
                return sol::make_object(L,                                  \
                    std::static_pointer_cast<ClassType>(ref));              \
            });                                                             \
        ClassRegistry::Get().RegisterBindLua(#ClassType,                    \
            [](sol::state& Lua) {                                            \
                Lua.new_usertype<ClassType>(#ClassType,                      \
                    sol::no_constructor,                                     \
                    sol::base_classes, sol::bases<BaseType, ##__VA_ARGS__>(),\
                    sol::meta_function::index,     InstanceIndex,            \
                    sol::meta_function::new_index, InstanceNewIndex          \
                );                                                           \
            });                                                              \
        return true;                                                        \
    }();

#define SLATE_ABSTRACT_CLASS_END(ClassType, BaseType, ...)                 \
        ClassRegistry::Get().Register(std::move(__desc));                  \
        ClassRegistry::Get().RegisterBindLua(#ClassType,                    \
            [](sol::state& Lua) {                                            \
                Lua.new_usertype<ClassType>(#ClassType,                      \
                    sol::no_constructor,                                     \
                    sol::base_classes, sol::bases<BaseType, ##__VA_ARGS__>(),\
                    sol::meta_function::index,     InstanceIndex,            \
                    sol::meta_function::new_index, InstanceNewIndex          \
                );                                                           \
            });                                                              \
        return true;                                                        \
    }();

#define SLATE_SIGNAL(ClassType, SignalName, FieldName)                         \
    static bool __slate_signal_##ClassType##_##SignalName = [] {               \
        ClassRegistry::Get().RegisterNativeMember(#ClassType,                  \
            [](sol::state& Lua, const std::string& TypeName) {                 \
                sol::usertype<ClassType> ut = Lua[TypeName];                   \
                ut[#SignalName] = sol::property(                               \
                    [](ClassType& self) -> Signal& { return self.FieldName; }  \
                );                                                             \
            });                                                                \
        return true;                                                           \
    }();