/*
    SlateX - 2026
*/
#pragma once
#include "Instance.hpp"
#include "../Math/Vector2.hpp"
#include "../Reflection/Reflection.hpp"
#include "../Reflection/PropTraits.hpp"

// GuiBase2d — abstract base for everything dat lives on a 2D screen
// (GuiObject and ScreenGui bof eventually trace back here, same as
// real Roblox). Holds da RESOLVED absolute pixel position/size —
// computed from Position/Size (UDim2, scale+offset relative to
// parent) by whatever renders da GUI tree (future GuiRenderer), not
// by dis class itself. GuiBase2d just stores da result and exposes it
// read-only, same way real Roblox's AbsolutePosition/AbsoluteSize work
// (you cant write to dem, dey reflect whatever da layout pass computed).
class GuiBase2d : public Instance {
public:
    explicit GuiBase2d(const std::string& ClassName) : Instance(ClassName) {}

    Vector2 GetAbsolutePosition() const { return m_absolutePosition; }
    Vector2 GetAbsoluteSize() const { return m_absoluteSize; }

    // called by da layout/render pass after resolving dis element's
    // UDim2 Position/Size against its parent's AbsoluteSize — C++-only,
    // no Lua write path (matches SLATE_PROP_READONLY below), same
    // reasoning as BaseScript.Content being C++-write-only
    void SetAbsolutePosition(Vector2 v) {
        m_absolutePosition = v;
        NotifyChanged("AbsolutePosition");
    }
    void SetAbsoluteSize(Vector2 v) {
        m_absoluteSize = v;
        NotifyChanged("AbsoluteSize");
    }

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "GuiBase2d") return true;
        return Instance::IsA(ClassName);
    }

private:
    Vector2 m_absolutePosition;
    Vector2 m_absoluteSize;
};

SLATE_CLASS_BEGIN(GuiBase2d, Instance)
    SLATE_PROP_READONLY(GuiBase2d, "AbsolutePosition", GetAbsolutePosition)
    SLATE_PROP_READONLY(GuiBase2d, "AbsoluteSize",      GetAbsoluteSize)
SLATE_ABSTRACT_CLASS_END(GuiBase2d, Instance)