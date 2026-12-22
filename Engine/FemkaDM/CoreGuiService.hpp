/*
    SlateX - 2026
*/
#pragma once
#include "Instance.hpp"
#include "ScreenGui.hpp"
#include <sol/sol.hpp>
#include <unordered_set>

// CoreGuiService — game.CoreGui. Two jobs:
//
//   Main — a ScreenGui, auto-created once dis service gets parented
//   (see da AncestryChanged hook in da .cpp, same shared_from_this-in-
//   a-constructor workaround Player uses for its own PlayerGui). Every
//   core script's own UI parents into dis ONE ScreenGui — GuiRenderer
//   draws it AFTER (on top of) da player's own PlayerGui content, same
//   as real Roblox's system UI always being foreground.
//
//   AddCore(SlxId, Path) — fetches+verifies+runs a core script (Join/
//   Core layer only, see da .cpp's security check) at ScriptLayer::
//   Core permissions, stores its require()-style return value into
//   Scripts at da given nested Path. Scripts is a PLAIN LUA TABLE, NOT
//   part of da Instance tree — dis lets a loaded core script expose
//   ARBITRARY methods (ShowError, whatever it wants) as ordinary Lua
//   functions callable directly off da path (game.CoreGui.Scripts.Gui.
//   Starter:ShowError(...)), someting Reflection-based Instance
//   properties (fixed, C++-defined per class) just cant do.
//
// On failure (HTTP error, bad signature, Lua error), AddCore reports
// via NetworkService.ErrorOccured instead of crashing — see
// SignedCodeFetcher.h for da non-crashing fetch+verify primitive dis
// uses, extracted from da OLD JoinScriptLoader (which used to just
// std::exit(0) on eider failure, no error message, no chance for
// anyting to react at all).
class CoreGuiService : public Instance {
public:
    CoreGuiService();

    bool AddCore(const std::string& SlxId, const std::string& Path, sol::this_state s);

    // returns da (lazily-created) Scripts table — sol::this_state needed
    // purely to create da table da FIRST time dis or AddCore gets called
    // before anyting's been loaded yet (a lua_State is required to make
    // any sol::table at all)
    sol::table GetScripts(sol::this_state s);

    InstanceRef GetMain() const { return m_main; }

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "CoreGui") return true;
        return Instance::IsA(ClassName);
    }

private:
    void ReportError(const std::string& Message);
    sol::table EnsureScripts(lua_State* L);

    InstanceRef m_main;
    sol::table  m_scripts; // invalid/empty until first EnsureScripts() call

    // guards against calling AddCore for da SAME Path while an earlier
    // call for dat SAME Path is still in flight (network fetch hasnt
    // returned yet). AddCore is a fully SYNCHRONOUS/blocking native
    // call (curl_easy_perform doesnt yield da Lua VM at all) — widout
    // dis, a script accidentally calling AddCore repeatedly for da
    // same Path (buggy retry logic, multiple overlapping processes
    // hammering da SAME server, whatever) hammers curl/OpenSSL wif
    // back-to-back HTTPS requests fast enough to eventually crash da
    // WHOLE process (SIGSEGV deep inside CRYPTO_malloc/PEM_read_bio_ex
    // — found da hard way). A script bug shouldnt be ABLE to take da
    // whole client down like dat, regardless of whose fault da repeat
    // calls actually were
    std::unordered_set<std::string> m_inFlight;
};

void RegisterCoreGuiServiceClass();