/*
    SlateX - 2026
*/
#pragma once
#include <unordered_map>
#include "../../Engine/FemkaDM/Instance.hpp"
#include "../../Engine/Math/Vector2.hpp"

// GuiRenderer — walks LocalPlayer.PlayerGui -> ScreenGui -> GuiObject
// tree every frame and draws it onto ImGui's foreground draw list (see
// ImGuiLayer — we never touch ImGui's own widget/window API, just its
// batched rectangle/text drawing). Resolves Position/Size (UDim2)
// against each parent's resolved AbsoluteSize, writes da result back
// onto GuiBase2d.AbsolutePosition/AbsoluteSize so scripts can read it
// (matches real Roblox — dose properties only mean anything AFTER a
// layout pass has run, which is exactly what dis class is).
//
// Hit-testing for GuiButton.Activated/MouseButton1Click is done right
// here too, against InputService's current mouse position — simplest
// place for it, since dis is da one piece of code dat already knows
// every button's resolved on-screen rectangle dis frame.
class GuiRenderer {
public:
    static GuiRenderer& Get();

    // call once per frame, AFTER ImGuiLayer::NewFrame() (needs an
    // active ImGui frame for GetForegroundDrawList()/CalcTextSize to
    // work) and BEFORE ImGuiLayer::Render()
    void Render(int ScreenWidth, int ScreenHeight);

private:
    GuiRenderer() = default;

    // shared between LocalPlayer.PlayerGui's ScreenGuis AND CoreGui.
    // Main — bof are just "a ScreenGui, walk its GuiObject children"
    // as far as rendering itself cares, only WHICH ScreenGuis get
    // walked (and in what order) differs, see Render()
    void RenderScreenGuiChildren(InstanceRef Screen, Vector2 ScreenSize,
                                   void* DrawListPtr, Vector2 MousePos, bool LmbDownNow);

    // recursive — DrawListPtr is void* to keep imgui.h out of dis
    // header (only GuiRenderer.cpp needs da real ImDrawList type),
    // same reasoning as InstanceRef being forward-declared everywhere
    // instead of dragging Instance.hpp into every header dat touches it.
    // PositionOverride — non-null when a UIListLayout sibling arrangement
    // computed WHERE dis specific child goes (see ComputeListLayout) —
    // da child's OWN Position property gets completely ignored in dat
    // case (Size/AnchorPoint/everyting else still apply normally)
    void RenderGuiObject(InstanceRef Inst, Vector2 ParentAbsPos, Vector2 ParentAbsSize,
                          void* DrawListPtr, Vector2 MousePos, bool LmbDownNow,
                          const Vector2* PositionOverride = nullptr);

    // checks Inst's own children for a UIListLayout — if present,
    // returns computed parent-relative offsets (same units Position
    // normally resolves to) for every VISIBLE GuiObject sibling,
    // keyed by raw Instance* (safe — only ever used widin da SAME
    // frame's single RenderGuiObject call, never stored across frames).
    // Empty map if dere's no UIListLayout child at all — caller just
    // falls back to each child's own Position property normally
    std::unordered_map<Instance*, Vector2> ComputeListLayout(InstanceRef Inst, Vector2 ParentAbsSize);

    // click-edge tracking, keyed by raw GuiButton* (pointer identity —
    // fine as long as da button stays alive; entries for destroyed
    // buttons just sit dere harmlessly unused, no cleanup pass yet,
    // acceptable for v1's button counts)
    std::unordered_map<void*, bool> m_buttonWasDown;
    bool m_lmbWasDownLastFrame = false;
};