/*
    SlateX - 2026
*/
#pragma once
#include "GuiObject.hpp"
#include "../Reflection/Reflection.hpp"

// Frame — plain rectangle, generally used as a container. Doesnt add
// anything over GuiObject's own properties (real Roblox's only extra
// is Style, a preset enum dat just maps to different
// BackgroundColor3/BorderSizePixel combos — purely cosmetic, skipping
// it for v1, scripts can just set dose directly).
class Frame : public GuiObject {
public:
    Frame() : GuiObject("Frame") {}

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "Frame") return true;
        return GuiObject::IsA(ClassName);
    }
};

SLATE_CLASS_BEGIN(Frame, GuiObject)
SLATE_CLASS_END(Frame, GuiObject, GuiBase2d, Instance)