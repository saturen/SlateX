/*
    SlateX - 2026
*/
#pragma once
#include "Instance.hpp"
#include "../Reflection/Reflection.hpp"

// PlayerGui — every Player automatically gets exactly one of dese as a
// child (see Player.hpp's AncestryChanged hook), same as real Roblox.
// Matches real Roblox's behavior of every Player (not just LocalPlayer)
// showing a PlayerGui in da explorer, even doh only LocalPlayer's
// actually gets rendered client-side — server-side Players get one too,
// it just sits dere empty/unrendered, harmless.
//
// Pure container for now — just a place to parent ScreenGuis under.
// Real Roblox's PlayerGui has extra stuff (GetTopbarTransparency,
// CurrentScreenOrientation, SelectionImageObject...) dats all skipped
// for v1, nobody needs it yet.
class PlayerGui : public Instance {
public:
    PlayerGui() : Instance("PlayerGui") {}

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "PlayerGui") return true;
        return Instance::IsA(ClassName);
    }
};

SLATE_CLASS_BEGIN(PlayerGui, Instance)
SLATE_NON_CREATABLE(PlayerGui, Instance)