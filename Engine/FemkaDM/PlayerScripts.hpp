/*
    SlateX - 2026
*/
#pragma once
#include "Instance.hpp"
#include "../Reflection/Reflection.hpp"

// PlayerScripts — every Player automatically gets exactly one of dese as
// a child, CLIENT-SIDE ONLY, same deal as PlayerGui (see its own doc
// comment + Player.hpp's AncestryChanged hook for da full "why" — real
// Roblox doesnt replicate dis as normal Instance-tree content eider,
// it's a side-local construct, never created server-side at all).
//
// Dis is where PlayerModule (movement/camera control, currently still
// hardcoded in HumanoidController.cpp/PhysicsService — dat's da whole
// point of dis class existing) is meant to end up living as an actual
// LocalScript/ModuleScript child, instead of being fetched via
// CoreGuiService::AddCore at ScriptLayer::Core like /PlayerModule/
// Camera currently is. Regular gameplay control code has no business
// running at Core permissions — dat elevated layer exists for actual
// engine/CoreGui-owned scripts, not game-authored player control logic.
//
// Pure container for now, exactly like PlayerGui — real Roblox's
// PlayerScripts also has stuff like IsDefaultCharacterControlsEnabled
// wired to CoreGui, all skipped for v1, nobody needs it yet. Cloning
// StarterPlayer.StarterPlayerScripts into dis on join isnt built yet
// eider — dat's da actual next step once dis container exists to clone INTO.
class PlayerScripts : public Instance {
public:
    PlayerScripts() : Instance("PlayerScripts") {}

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "PlayerScripts") return true;
        return Instance::IsA(ClassName);
    }
};

SLATE_CLASS_BEGIN(PlayerScripts, Instance)
SLATE_NON_CREATABLE(PlayerScripts, Instance)