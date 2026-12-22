/*
    SlateX - 2026
*/
#pragma once
#include "Instance.hpp"
#include "../Reflection/Reflection.hpp"
#include "../Reflection/PropTraits.hpp"

// ScreenGui — primary on-screen container. Deliberately does NOT
// inherit GuiObject, same as real Roblox (it's LayerCollector ->
// GuiBase2d, skipping GuiObject entirely) — a ScreenGui has no
// Position/Size/AnchorPoint of its own, it just covers da whole
// screen and holds GuiObjects as children. Also skips GuiBase2d here
// (no AbsolutePosition/AbsoluteSize concept for da screen itself
// eider) — straight off Instance, matching da "doesnt need it" shape.
class ScreenGui : public Instance {
public:
    ScreenGui() : Instance("ScreenGui") {}

    bool GetEnabled() const { return m_enabled; }
    void SetEnabled(bool v) { m_enabled = v; NotifyChanged("Enabled"); }

    // higher draws on top of other ScreenGuis (between DIFFERENT
    // ScreenGui containers — ZIndex on GuiObject handles ordering
    // WITHIN one of dem)
    int  GetDisplayOrder() const { return m_displayOrder; }
    void SetDisplayOrder(int v) { m_displayOrder = v; NotifyChanged("DisplayOrder"); }

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "ScreenGui") return true;
        return Instance::IsA(ClassName);
    }

private:
    bool m_enabled      = true;
    int  m_displayOrder = 0;
};

SLATE_CLASS_BEGIN(ScreenGui, Instance)
    SLATE_PROP(ScreenGui, "Enabled",      GetEnabled,      SetEnabled)
    SLATE_PROP(ScreenGui, "DisplayOrder", GetDisplayOrder, SetDisplayOrder)
SLATE_CLASS_END(ScreenGui, Instance)