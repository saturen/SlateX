/*
    SlateX - 2026
*/
#pragma once
#include "Instance.hpp"
#include "../Math/UDim.hpp"
#include "../Reflection/Reflection.hpp"
#include "../Reflection/PropTraits.hpp"
#include "../Reflection/EnumRegistry.hpp"

// UIListLayout — matches real Roblox's class of da same name
// (https://robloxapi.github.io/ref/class/UIListLayout.html), trimmed
// to da practical v1 subset. NOT a GuiObject itself (no Position/Size/
// visual properties at all) — it's a pure LAYOUT MODIFIER dat gets
// parented UNDER a GuiObject (Frame, ScreenGui, whatever) and
// rearranges dat parent's OTHER GuiObject children into a list,
// overriding deir own Position property entirely (Size is still
// respected). GuiRenderer checks for one of dese among a container's
// children every frame (see GuiRenderer::ComputeListLayout) — dis
// class itself is purely data, no layout MATH lives here at all.
//
// FillDirection (int): 0=Horizontal, 1=Vertical (default).
// SortOrder (int): 0=LayoutOrder (see GuiObject.LayoutOrder), 1=Name.
// HorizontalAlignment/VerticalAlignment (int): 0=Left/Top, 1=Center
// (default for bof), 2=Right/Bottom — same convention as TextLabel's
// own TextXAlignment/TextYAlignment, for consistency across da whole
// GUI system rader dan inventing a separate scheme just for dis class.
//
// NOTE: only ONE FillDirection's cross-axis alignment matters at a
// time — for FillDirection=Vertical, VerticalAlignment positions da
// WHOLE STACK (top/center/bottom of da container), HorizontalAlignment
// positions EACH child widin its own row (left/center/right) — and
// vice versa for FillDirection=Horizontal. Matches real Roblox's own
// (slightly confusing at first) semantics here exactly.
class UIListLayout : public Instance {
public:
    UIListLayout() : Instance("UIListLayout") {}

    int GetFillDirection() const { return m_fillDirection; }
    void SetFillDirection(int v) { m_fillDirection = v; NotifyChanged("FillDirection"); }

    int GetSortOrder() const { return m_sortOrder; }
    void SetSortOrder(int v) { m_sortOrder = v; NotifyChanged("SortOrder"); }

    int GetHorizontalAlignment() const { return m_horizontalAlignment; }
    void SetHorizontalAlignment(int v) { m_horizontalAlignment = v; NotifyChanged("HorizontalAlignment"); }

    int GetVerticalAlignment() const { return m_verticalAlignment; }
    void SetVerticalAlignment(int v) { m_verticalAlignment = v; NotifyChanged("VerticalAlignment"); }

    UDim GetPadding() const { return m_padding; }
    void SetPadding(UDim v) { m_padding = v; NotifyChanged("Padding"); }

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "UIListLayout") return true;
        return Instance::IsA(ClassName);
    }

private:
    int  m_fillDirection       = 1; // Vertical
    int  m_sortOrder           = 0; // LayoutOrder
    int  m_horizontalAlignment = 1; // Center
    int  m_verticalAlignment   = 1; // Center
    UDim m_padding;
};

SLATE_CLASS_BEGIN(UIListLayout, Instance)
    SLATE_PROP(UIListLayout, "FillDirection",       GetFillDirection,       SetFillDirection)
    SLATE_PROP(UIListLayout, "SortOrder",           GetSortOrder,           SetSortOrder)
    SLATE_PROP(UIListLayout, "HorizontalAlignment", GetHorizontalAlignment, SetHorizontalAlignment)
    SLATE_PROP(UIListLayout, "VerticalAlignment",   GetVerticalAlignment,   SetVerticalAlignment)
    SLATE_PROP(UIListLayout, "Padding",             GetPadding,             SetPadding)
SLATE_CLASS_END(UIListLayout, Instance)

namespace UIListLayoutEnums {
    enum class FillDirection       { Horizontal = 0, Vertical = 1 };
    enum class SortOrder           { LayoutOrder = 0, Name = 1 };
    enum class HorizontalAlignment { Left = 0, Center = 1, Right = 2 };
    enum class VerticalAlignment   { Top = 0, Center = 1, Bottom = 2 };
}

SLATE_ENUM("FillDirection",       UIListLayoutEnums::FillDirection)
SLATE_ENUM("SortOrder",           UIListLayoutEnums::SortOrder)
SLATE_ENUM("HorizontalAlignment", UIListLayoutEnums::HorizontalAlignment)
SLATE_ENUM("VerticalAlignment",   UIListLayoutEnums::VerticalAlignment)