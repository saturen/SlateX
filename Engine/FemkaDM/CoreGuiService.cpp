/*
    SlateX - 2026
*/
#include "CoreGuiService.hpp"
#include "DataModel.hpp"
#include "NetworkService.hpp"
#include "../Reflection/Reflection.hpp"
#include "../Scripting/KakaScheduler.hpp"
#include "../Scripting/LuaSandbox.hpp"
#include "../JoinScript/AssetResolver.hpp"
#include <iostream>

CoreGuiService::CoreGuiService() : Instance("CoreGui") {
    // same shared_from_this-in-a-constructor workaround Player.hpp
    // uses for its own PlayerGui — Self arrives already-wrapped via da
    // AncestryChanged callback's own parameter, no shared_from_this()
    // call needed (which would throw, dis object isnt shared_ptr-
    // wrapped yet during its OWN constructor body)
    AncestryChanged = [this](InstanceRef Self, InstanceRef NewParent) {
        if (!NewParent) return;
        if (m_main) return; // already created

        auto Main = ClassRegistry::Get().Create("ScreenGui");
        if (!Main) return; // shouldnt happen, ScreenGui's factory registers at static-init time
        Main->SetName("Main");
        Main->SetParent(Self);
        m_main = Main;
    };
}

sol::table CoreGuiService::EnsureScripts(lua_State* L) {
    if (!m_scripts.valid())
        m_scripts = sol::state_view(L).create_table();
    return m_scripts;
}

sol::table CoreGuiService::GetScripts(sol::this_state s) {
    return EnsureScripts(s);
}

void CoreGuiService::ReportError(const std::string& Message) {
    std::cerr << "[CoreGuiService] " << Message << "\n";
    auto NetSvc = DataModel::GetNetworkService();
    if (!NetSvc) return;
    lua_State* L = KakaScheduler::Get().GetLua().lua_state();
    NetSvc->ErrorOccured.Fire({ sol::make_object(L, Message) });
}

bool CoreGuiService::AddCore(const std::string& SlxId, const std::string& Path, sol::this_state s) {
    // SECURITY — same reasoning as NetworkService::Host/Connect's own
    // gate: game.CoreGui is reachable via da normal Instance tree from
    // ANY script layer, so a Game-layer script calling AddCore itself
    // would otherwise be a straight privilege-escalation hole (loading
    // arbitrary code at Core-tier permissions). Da check has to live
    // HERE, inside da method, since Instance-tree navigation isnt
    // layer-restricted at all (unlike da explicit per-layer global
    // whitelist LuaSandbox::PopulateEnv builds for actual globals)
    ScriptLayer CallerLayer = KakaScheduler::Get().GetCurrentLayer();
    if (CallerLayer != ScriptLayer::Join && CallerLayer != ScriptLayer::Core) {
        std::cerr << "[CoreGuiService] AddCore('" << SlxId << "'): only Join/Core layer scripts may call dis, ignoring\n";
        return false;
    }

    // dedup — see m_inFlight's own doc comment in da header for da
    // full "why" (a script hammering AddCore for da SAME Path
    // repeatedly, for whatever reason, used to be able to crash da
    // WHOLE process via back-to-back curl/OpenSSL calls). RAII guard
    // so m_inFlight.erase(Path) happens no matter which of dis
    // function's several return points actually fires
    if (m_inFlight.find(Path) != m_inFlight.end()) {
        std::cerr << "[CoreGuiService] AddCore('" << SlxId << "'): already loading '" << Path << "', ignoring duplicate call\n";
        return false;
    }
    m_inFlight.insert(Path);
    struct InFlightGuard {
        std::unordered_set<std::string>& Set;
        std::string P;
        ~InFlightGuard() { Set.erase(P); }
    } Guard{ m_inFlight, Path };

    // resolves "slxid://<id>" and fetches+verifies its Lua source —
    // see AssetResolver's own doc comment for da real backend contract
    // (POST id=<id> to /Assets/Asset, confirmed via curl)
    auto Fetch = AssetResolver::Resolve(SlxId);
    if (!Fetch.Success) {
        ReportError("AddCore('" + SlxId + "'): " + Fetch.ErrorMessage);
        return false;
    }

    // DIAG — confirms wedder da FETCHED CONTENT itself is already
    // wrong (server/resolver bug) before it ever reaches Lua/KakaScheduler
    std::cout << "[CoreGuiService] DIAG fetched for SlxId='" << SlxId << "' Path='" << Path
               << "' codeSize=" << Fetch.Code.size()
               << " first40=\"" << Fetch.Code.substr(0, 40) << "\"\n";

    sol::state_view Lua(s);
    auto LoadResult = Lua.load(Fetch.Code, Path, sol::load_mode::text);
    if (!LoadResult.valid()) {
        sol::error Err = LoadResult;
        ReportError("AddCore('" + SlxId + "'): script error: " + Err.what());
        return false;
    }

    // ScriptLayer::Core — elevated vs regular Game-layer scripts/
    // modules (ModuleScript::Require always hardcodes Game, on
    // purpose, see its own comment on why), but widout Join's
    // HostServer/ConnectServer lazeyka specifically (see LuaSandbox::
    // PopulateEnv's layer==Join-only block)
    sol::protected_function Fn = LoadResult;
    sol::environment Env(Lua, sol::create, Lua.globals());
    sol::table SandboxEnv = LuaSandbox::CreateEnv(KakaScheduler::Get().GetLua(), ScriptLayer::Core);
    for (auto& Kv : SandboxEnv)
        Env.set(Kv.first, Kv.second);
    Env["_G"] = Env;
    Env.set_on(Fn);

    sol::protected_function_result Result = Fn();
    if (!Result.valid()) {
        sol::error Err = Result;
        ReportError("AddCore('" + SlxId + "'): runtime error: " + Err.what());
        return false;
    }

    sol::object ModuleResult = Result.return_count() > 0
        ? Result.get<sol::object>(0)
        : sol::make_object(Lua, sol::lua_nil);

    // split Path on '/', ignoring empty segments (leading/trailing/
    // doubled slashes) — "/Gui/Starter" -> {"Gui", "Starter"}
    std::vector<std::string> Segments;
    {
        std::string Cur;
        for (char C : Path) {
            if (C == '/') {
                if (!Cur.empty()) Segments.push_back(Cur);
                Cur.clear();
            } else {
                Cur += C;
            }
        }
        if (!Cur.empty()) Segments.push_back(Cur);
    }
    if (Segments.empty()) {
        ReportError("AddCore('" + SlxId + "'): empty Path");
        return false;
    }

    // walk/create every segment except da last as a nested table —
    // da last segment gets da module's own return value directly
    sol::table Scripts = EnsureScripts(s);
    sol::table Cur = Scripts;
    for (size_t i = 0; i + 1 < Segments.size(); i++) {
        sol::object Existing = Cur.raw_get<sol::object>(Segments[i]);
        if (Existing.is<sol::table>()) {
            Cur = Existing.as<sol::table>();
        } else {
            sol::table NewTable = Lua.create_table();
            Cur[Segments[i]] = NewTable;
            Cur = NewTable;
        }
    }
    Cur[Segments.back()] = ModuleResult;

    // Init() convention — called once loaded, colon-style
    // (Result.Init(Result)) if da returned table has one.
    //
    // MUST run as a genuine KakaScheduler task (SpawnWithArgs), NOT a
    // raw sol::protected_function call — Init() is JUST a normal Lua
    // function as far as da script is concerned, and a script has
    // every reason to expect it can wait()/yield inside Init() like
    // anywhere else (Starter's own Init() is careful to wrap any
    // wait()-ing in its OWN spawn(), but PlayerList's Init() calls
    // wait() DIRECTLY at its own top level — completely reasonable
    // code to write, widout knowing dis distinction matters at all).
    // Calling a yielding function across a raw C-call boundary (a
    // straight protected_function() invocation from C++, no coroutine
    // wrapper) is illegal in Lua and corrupts da coroutine/stack state
    // instead of cleanly erroring in dis build — da corruption doesnt
    // crash immediately, it just sits dere until some UNRELATED later
    // allocation touches da damaged memory (found da hard way: a
    // SIGSEGV deep inside OpenSSL's own allocator, several HTTP calls
    // later, wif da actual bad Init() call nowhere near da backtrace).
    // Routing through SpawnWithArgs makes Init() a properly-yieldable
    // coroutine, exactly like any oder spawned task — safe no matter
    // what da script's Init() does internally
    if (ModuleResult.is<sol::table>()) {
        sol::table ResultTable = ModuleResult.as<sol::table>();
        sol::object InitFn = ResultTable.raw_get<sol::object>("Init");
        if (InitFn.is<sol::function>()) {
            // DIAG — confirms wedder da CORRECT InitFn (matching dis
            // SPECIFIC Path) is what's actually being handed to
            // SpawnWithArgs. Lua's own tostring() gives an address-like
            // string for a function value ("function: 0x...") — if TWO
            // different Paths ever print da SAME address here, dat
            // proves dey ended up sharing da SAME Lua function object
            // somehow (a real aliasing bug), NOT just a scheduler
            // naming/display issue
            sol::function RawInitFn = InitFn.as<sol::function>();
            sol::function ToStringFn = Lua["tostring"];
            std::string FnIdentity = ToStringFn(RawInitFn);
            std::cout << "[CoreGuiService] DIAG about to SpawnWithArgs for Path='" << Path
                       << "' InitFn=" << FnIdentity << "\n";

            KakaScheduler::Get().SpawnWithArgs(
                RawInitFn,
                { ResultTable },
                "CoreScriptInit:" + Path,
                ScriptLayer::Core
            );
        }
    }

    std::cout << "[CoreGuiService] Loaded core script '" << SlxId << "' at " << Path << "\n";
    return true;
}

// =============================================
//  Lua registration
// =============================================
void RegisterCoreGuiServiceClass() {
    ClassDescriptor Desc;
    Desc.className     = "CoreGui";
    Desc.baseClassName = "Instance";
    Desc.luaCreatable = false;   // lua-only restriction, C++ factory stays
    ClassRegistry::Get().Register(std::move(Desc));

    ClassRegistry::Get().RegisterFactory("CoreGui",
        [] { return std::make_shared<CoreGuiService>(); });

    ClassRegistry::Get().RegisterPush("CoreGui",
        [](InstanceRef ref, sol::state_view L) -> sol::object {
            return sol::make_object(L, std::static_pointer_cast<CoreGuiService>(ref));
        });

    ClassRegistry::Get().RegisterBindLua("CoreGui",
        [](sol::state& Lua) {
            Lua.new_usertype<CoreGuiService>("CoreGui",
                sol::no_constructor,
                sol::base_classes, sol::bases<Instance>(),
                sol::meta_function::index,     InstanceIndex,
                sol::meta_function::new_index, InstanceNewIndex,

                "Scripts", sol::property(&CoreGuiService::GetScripts),
                "AddCore", &CoreGuiService::AddCore
            );
        });
}