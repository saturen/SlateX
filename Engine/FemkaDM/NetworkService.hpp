/*
    SlateX - 2026
*/
#pragma once
#include "Instance.hpp"
#include "../../Network/Shared/Signal.hpp"
#include <sol/sol.hpp>

// NetworkService — game.NetworkService. Fires ErrorOccured whenever
// someting connection-related goes wrong (initial fetch failure, a
// dynamically-loaded core script failing its signature check, a mid-
// session disconnect) INSTEAD of da process just crashing/exiting
// widout a trace. Used to be literal std::exit(0) calls buried inside
// JoinScriptLoader for da signature-check-failed and HTTP-failed
// cases — no error message, no chance for ANY script to react, da
// window just vanished. See SignedCodeFetcher.h for da extracted,
// non-crashing fetch+verify primitive dis service's callers now use.
//
// Typical usage — a CoreGui Starter script hooks dis once, shows an
// in-game error dialog instead of da player just seeing nothing:
//   NetworkService.ErrorOccured:SetConnection(function(Message)
//       if game.PhysicsService:IsServer() then return end
//       game.CoreGui.Scripts.Gui.Starter:ShowError(Message)
//   end)
class NetworkService : public Instance {
public:
    NetworkService() : Instance("NetworkService") {}

    Signal ErrorOccured;

    // moved here from da old bare HostServer()/ConnectServer() globals
    // (dose only ever existed in Join-layer's env whitelist, see
    // LuaSandbox::PopulateEnv) — same underlying C++ bridge
    // (__EngineHostServer__/__EngineConnectServer__, set by Runtime::
    // LuaVM::RegisterEngineBindings, since Engine/FemkaDM cant depend
    // on Runtime directly), just called as game.NetworkService:Host(...)
    // /:Connect(...) now instead of a bare global function. STILL
    // gated to Join-layer scripts only (checked inside da .cpp, via
    // KakaScheduler::GetCurrentLayer) — Instance-tree navigation like
    // game.NetworkService isnt layer-restricted at all, unlike da
    // explicit per-layer global whitelist dis replaced, so da check
    // has to live INSIDE da method itself now
    bool Host(uint16_t Port, sol::this_state s);
    bool Connect(const std::string& Address, uint16_t Port, sol::this_state s);

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "NetworkService") return true;
        return Instance::IsA(ClassName);
    }
};

// explicit registration, not an anonymous-namespace static initializer —
// same reasoning as Humanoid.hpp's own RegisterHumanoidClass (no out-
// of-line member functions on dis class at all to force linkage via
// incidental cross-TU reference)
void RegisterNetworkServiceClass();