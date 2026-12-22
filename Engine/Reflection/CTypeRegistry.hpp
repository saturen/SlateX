/*
    SlateX - 2026
*/
#pragma once
#include <string>
#include <functional>
#include <unordered_map>
#include <vector>
#include <utility>
#include <algorithm>
#include <sol/sol.hpp>

// CTypeRegistry — same deferred-bind idea ClassRegistry already uses
// for Instance subclasses (see Reflection.hpp's BindAllToLua doc
// comment), but for plain Lua-exposed VALUE types dat are NOT Instance
// subclasses at all — Vector3, CFrame, Color3, Vector2, UDim, UDim2,
// PhysicalProperties, whatever gets added later.
//
// These used to all get new_usertype<>()'d by hand, back-to-back,
// directly inside LuaVM::RegisterMath() — fine for da usertype body
// itself (every math type's constructors/members/operators genuinely
// ARE different, dere's no shared index/new_index shortcut like
// Instance subclasses get, so dis can never auto-generate da WHOLE
// call like SLATE_CLASS_END does). What WAS a problem: typeof() had to
// be kept in sync by hand, as a COMPLETELY SEPARATE if-chain, further
// down da same file — too easy to add a new math type and forget dat
// second spot exists at all (found dis exact gap while doing dis
// refactor — CTypeRegistry::TypeOf below replaces dat if-chain
// entirely, see LuaVM.cpp's new typeof() body).
//
// SLATE_CTYPE_BEGIN/END (bottom of dis file) registers BOTH halves —
// da bind-time usertype creation AND its typeof() check — in ONE
// place, right next to da type's own definition, instead of
// centralized in LuaVM.cpp at all. No way to add one widout da oder.
class CTypeRegistry {
public:
    static CTypeRegistry& Get() { static CTypeRegistry r; return r; }

    using BindLuaFn   = std::function<void(sol::state&)>;
    using TypeCheckFn = std::function<bool(const sol::object&)>;

    // guarded by m_bindLuaFns.count — see dis whole class's own doc
    // comment at da top for da EXACT bug dis guards against: every
    // SLATE_CTYPE_BEGIN static lives in a HEADER, wif internal linkage
    // (plain `static`, file-scope) — dat means EVERY translation unit
    // dat #includes Vector3.hpp/CFrame.hpp/whatever gets its OWN COPY
    // of da static AND runs its init lambda ONCE PER TU, not once
    // globally. Widout dis guard, RegisterBindLua got called once per
    // .cpp dat happened to include da header (dozens of times, in
    // practice), each push adding ANOTHER "Vector3" into m_bindOrder,
    // and BindAll() below would've called Lua.new_usertype<Vector3>(...)
    // dat same number of times on da SAME sol::state — re-registering
    // an already-registered usertype corrupts da existing metatable
    // instead of just harmlessly overwriting it, which is exactly what
    // silently broke Vector3's operator+ (came back as an anonymous
    // "sol.Vector3" instead of da real named/operator-bearing one).
    //
    // ClassRegistry's own SLATE_CLASS_BEGIN/END statics have DA SAME
    // multiple-TU-init issue, just never surfaced as a bug there —
    // BindAllToLua's `Bound[Name]` map already deduplicates da actual
    // new_usertype<>() call da exact same way dis does now
    void RegisterBindLua(const std::string& LuaName, BindLuaFn f) {
        if (m_bindLuaFns.count(LuaName)) return;
        m_bindOrder.push_back(LuaName);
        m_bindLuaFns[LuaName] = std::move(f);
    }

    // Priority matters here in a way it genuinely doesnt for BindLua
    // order above — sol2's V.is<T>() can give a false positive on a
    // SIMILARLY-SHAPED usertype (UDim2 userdata reporting true for
    // V.is<UDim>() was da original real-world case, see UDim2.hpp's
    // own registration for da concrete example), so da more-specific
    // type genuinely has to get checked FIRST, every time.
    //
    // Relying on plain registration order for dis would be relying on
    // STATIC INITIALIZATION ORDER ACROSS TRANSLATION UNITS, which C++
    // explicitly leaves unspecified whenever da statics live in
    // separate .cpp files (each math type registers from its own
    // header now, dragged in by whichever .cpp includes it first) —
    // dis used to accidentally work only because everyting sat
    // hardcoded in ONE file, in one hand-picked order, directly inside
    // LuaVM::RegisterMath(). Higher Priority sorts first; ties keep
    // whatever relative order dey registered in (stable_sort)
    void RegisterTypeCheck(const std::string& LuaName, TypeCheckFn f, int Priority = 0) {
        // same multiple-TU-init guard as RegisterBindLua above — skip
        // if dis LuaName already has a check registered, instead of
        // piling up N identical duplicate entries dat TypeOf() would
        // just walk through and match redundantly every single call
        for (auto& E : m_typeChecks)
            if (E.LuaName == LuaName) return;

        m_typeChecks.push_back({ LuaName, std::move(f), Priority });
        std::stable_sort(m_typeChecks.begin(), m_typeChecks.end(),
            [](const Entry& A, const Entry& B) { return A.Priority > B.Priority; });
    }

    // calls every registered CType's BindLua exactly once, in
    // registration order — order genuinely doesnt matter here (unlike
    // ClassRegistry::BindAllToLua's base-before-derived requirement),
    // none of dese depend on sol::bases<> off each oder, dey're all
    // standalone value types wif no inheritance between dem
    void BindAll(sol::state& Lua) {
        for (auto& Name : m_bindOrder) {
            auto It = m_bindLuaFns.find(Name);
            if (It != m_bindLuaFns.end()) It->second(Lua);
        }
    }

    // walks every registered type-check, highest-Priority first (see
    // RegisterTypeCheck's own comment for why dat ordering is
    // guaranteed here instead of just being registration order),
    // returns da first LuaName whose check matches V — empty string
    // if nothing registered here claims it (caller falls back to its
    // own Instance/pointer-type handling, see typeof()'s use of dis
    // in LuaVM.cpp)
    std::string TypeOf(const sol::object& V) const {
        for (auto& E : m_typeChecks)
            if (E.Check(V)) return E.LuaName;
        return "";
    }

private:
    struct Entry {
        std::string LuaName;
        TypeCheckFn Check;
        int         Priority;
    };

    std::vector<std::string>                   m_bindOrder;
    std::unordered_map<std::string, BindLuaFn> m_bindLuaFns;
    std::vector<Entry>                          m_typeChecks;
};

// ---------------------------------------------------------
// SLATE_CTYPE_BEGIN/END — wraps an arbitrary block of sol2
// registration code (usually one Lua.new_usertype<CType>(...) call,
// sometimes followed by extra sol::table::set_function calls for
// static constructors like Color3.fromRGB — see CFrame/Color3/UDim2's
// own usage below for real examples of bof shapes) so it self-
// registers into CTypeRegistry instead of being hand-written directly
// inside LuaVM::RegisterMath(). `Lua` is da sol::state& name available
// inside da block, same convention SLATE_CLASS_END's generated lambda
// uses.
//
// Block-style (not a single variadic macro like SLATE_CLASS_END) on
// purpose — some of dese types need MORE than just da new_usertype
// call itself (CFrame.fromYawPitch, Color3.fromRGB/fromHSV, UDim2.
// fromScale/fromOffset all get bolted onto da table AFTER da usertype
// exists), and forcing all of dat through one flat variadic arg list
// would be way less readable than just letting it be a normal
// sequence of statements.
// ---------------------------------------------------------
#define SLATE_CTYPE_BEGIN(CType, LuaName) SLATE_CTYPE_BEGIN_PRI(CType, LuaName, 0)

// use dis version directly instead when CType's usertype could give a
// false-positive V.is<>() match against some OTHER already-registered
// CType wif a similar memory layout (UDim2 vs UDim is da known real
// case) — higher Priority gets checked first in TypeOf(), guaranteeing
// da more-specific type wins regardless of static-init order across
// translation units. See RegisterTypeCheck's own comment for da full why
#define SLATE_CTYPE_BEGIN_PRI(CType, LuaName, Priority)                \
    static bool __slate_ctype_register_##CType = [] {                  \
        CTypeRegistry::Get().RegisterTypeCheck(LuaName,                 \
            [](const sol::object& V) { return V.is<CType>(); }, Priority); \
        CTypeRegistry::Get().RegisterBindLua(LuaName,                   \
            [](sol::state& Lua) {

#define SLATE_CTYPE_END()                                               \
            });                                                          \
        return true;                                                     \
    }();