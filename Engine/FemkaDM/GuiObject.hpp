/*
    SlateX - 2026
*/
#pragma once
#include <algorithm>
#include "GuiBase2d.hpp"
#include "../Math/UDim2.hpp"
#include "../Math/Color3.hpp"
#include "../Reflection/Reflection.hpp"
#include "../Reflection/PropTraits.hpp"
#include "../Reflection/EnumRegistry.hpp"

enum class BorderMode {
    Outline = 0,
    Middle  = 1,
    Inset   = 2
};

template <>
struct PropTraits<BorderMode> {
    static constexpr auto kType = PropTraits<int>::kType;

    // Было void, должно быть sol::object
    static sol::object ToLua(BorderMode v, lua_State* L) {
        return PropTraits<int>::ToLua(static_cast<int>(v), L);
    }

    static std::optional<BorderMode> FromLua(const sol::object& v) {
        if (auto res = PropTraits<int>::FromLua(v))
            return static_cast<BorderMode>(*res);
        return std::nullopt;
    }

    static std::string Serialize(BorderMode v) {
        return PropTraits<int>::Serialize(static_cast<int>(v));
    }

    static BorderMode Deserialize(const std::string& s) {
        return static_cast<BorderMode>(PropTraits<int>::Deserialize(s));
    }
};

// GuiObject — abstract base for all interactive/visual 2D UI elements
// (Frame, TextLabel, GuiButton and its subclasses). Mirrors real
// Roblox's GuiObject — Position/Size are UDim2 (scale+offset relative
// to da parent), AnchorPoint shifts da origin point dat Position/Size
// are measured from. Real Roblox has ~50 members on dis class (drag
// events, selection/gamepad nav, tweening, haptics...) — dis is da
// practical subset dat actually matters for a v1: enough to build and
// style a basic UI tree and tell when it gets clicked.
class GuiObject : public GuiBase2d {
public:
    explicit GuiObject(const std::string& ClassName) : GuiBase2d(ClassName) {}

    UDim2 GetPosition() const { return m_position; }
    void  SetPosition(UDim2 v) { m_position = v; NotifyChanged("Position"); }

    UDim2 GetSize() const { return m_size; }
    void  SetSize(UDim2 v) { m_size = v; NotifyChanged("Size"); }

    // 0,0 = top-left (default), 0.5,0.5 = centered, 1,1 = bottom-right —
    // shifts which point of dis element Position is measured FROM and
    // which point Size expands AROUND. da actual math lives in da
    // future GuiRenderer's layout pass, dis is just da stored value
    Vector2 GetAnchorPoint() const { return m_anchorPoint; }
    void    SetAnchorPoint(Vector2 v) { m_anchorPoint = v; NotifyChanged("AnchorPoint"); }

    bool GetVisible() const { return m_visible; }
    void SetVisible(bool v) { m_visible = v; NotifyChanged("Visible"); }

    Color3 GetBackgroundColor3() const { return m_backgroundColor3; }
    void   SetBackgroundColor3(Color3 v) { m_backgroundColor3 = v; NotifyChanged("BackgroundColor3"); }

    float GetBackgroundTransparency() const { return m_backgroundTransparency; }
    void  SetBackgroundTransparency(float v) {
        m_backgroundTransparency = std::clamp(v, 0.f, 1.f);
        NotifyChanged("BackgroundTransparency");
    }

    Color3 GetBorderColor3() const { return m_borderColor3; }
    void   SetBorderColor3(Color3 v) { m_borderColor3 = v; NotifyChanged("BorderColor3"); }

    BorderMode GetBorderMode() const { return m_borderMode; }
    void    SetBorderMode(BorderMode v) { m_borderMode = v; NotifyChanged("BorderMode"); }

    int  GetBorderSizePixel() const { return m_borderSizePixel; }
    void SetBorderSizePixel(int v) { m_borderSizePixel = v; NotifyChanged("BorderSizePixel"); }

    // higher draws on top of lower, same sibling-Z-order convention as
    // real Roblox (only matters between siblings under da same parent)
    int  GetZIndex() const { return m_zIndex; }
    void SetZIndex(int v) { m_zIndex = v; NotifyChanged("ZIndex"); }

    // used by UIListLayout (and any future grid/table layout) to
    // decide relative ORDER among siblings when SortOrder==LayoutOrder
    // — completely separate concern from ZIndex (dat's DRAW/paint
    // depth, dis is ARRANGEMENT order). A GuiObject widout any layout-
    // modifier sibling just ignores dis entirely, same as real Roblox
    int  GetLayoutOrder() const { return m_layoutOrder; }
    void SetLayoutOrder(int v) { m_layoutOrder = v; NotifyChanged("LayoutOrder"); }

    bool GetClipsDescendants() const { return m_clipsDescendants; }
    void SetClipsDescendants(bool v) { m_clipsDescendants = v; NotifyChanged("ClipsDescendants"); }

    // whether dis element responds to input at all — false means clicks/
    // hovers pass straight through to whatever's behind it. real Roblox
    // calls dis "Active", keeping da name for consistency
    bool GetActive() const { return m_active; }
    void SetActive(bool v) { m_active = v; NotifyChanged("Active"); }

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "GuiObject") return true;
        return GuiBase2d::IsA(ClassName);
    }

private:
    UDim2      m_position;
    UDim2      m_size                     = UDim2::FromOffset(100, 100);
    Vector2    m_anchorPoint;
    bool       m_visible                  = true;
    Color3     m_backgroundColor3         = Color3(1.f, 1.f, 1.f);
    float      m_backgroundTransparency   = 0.f;
    Color3     m_borderColor3             = Color3(0.f, 0.f, 0.f);
    int        m_borderSizePixel          = 1;
    int        m_zIndex                   = 1;
    int        m_layoutOrder              = 0;
    BorderMode m_borderMode               = BorderMode::Outline; // Outer
    bool       m_clipsDescendants         = false;
    bool       m_active                   = true;
};

SLATE_ENUM("BorderMode", BorderMode)

SLATE_CLASS_BEGIN(GuiObject, GuiBase2d)
    SLATE_PROP(GuiObject, "Position",                GetPosition,                SetPosition)
    SLATE_PROP(GuiObject, "Size",                    GetSize,                    SetSize)
    SLATE_PROP(GuiObject, "AnchorPoint",             GetAnchorPoint,             SetAnchorPoint)
    SLATE_PROP(GuiObject, "Visible",                 GetVisible,                 SetVisible)
    SLATE_PROP(GuiObject, "BackgroundColor3",        GetBackgroundColor3,        SetBackgroundColor3)
    SLATE_PROP(GuiObject, "BackgroundTransparency",  GetBackgroundTransparency,  SetBackgroundTransparency)
    SLATE_PROP(GuiObject, "BorderColor3",            GetBorderColor3,            SetBorderColor3)
    SLATE_PROP(GuiObject, "BorderMode",              GetBorderMode,              SetBorderMode)
    SLATE_PROP(GuiObject, "BorderSizePixel",         GetBorderSizePixel,         SetBorderSizePixel)
    SLATE_PROP(GuiObject, "ZIndex",                  GetZIndex,                  SetZIndex)
    SLATE_PROP(GuiObject, "LayoutOrder",              GetLayoutOrder,             SetLayoutOrder)
    SLATE_PROP(GuiObject, "ClipsDescendants",        GetClipsDescendants,        SetClipsDescendants)
    SLATE_PROP(GuiObject, "Active",                  GetActive,                  SetActive)
SLATE_ABSTRACT_CLASS_END(GuiObject, GuiBase2d, Instance)