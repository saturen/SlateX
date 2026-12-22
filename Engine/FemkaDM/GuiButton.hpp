/*
    SlateX - 2026
*/
#pragma once
#include "GuiObject.hpp"
#include "../../Network/Shared/Signal.hpp"
#include "../Reflection/Reflection.hpp"

class GuiButton : public GuiObject {
public:
    explicit GuiButton(const std::string& ClassName) : GuiObject(ClassName) {}

    Signal Activated;
    Signal MouseButton1Click;
    Signal MouseButton2Click;

    bool GetAutoButtonColor() const { return m_autoButtonColor; }
    void SetAutoButtonColor(bool v) { m_autoButtonColor = v; NotifyChanged("AutoButtonColor"); }

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "GuiButton") return true;
        return GuiObject::IsA(ClassName);
    }

private:
    bool m_autoButtonColor = true;
};

SLATE_CLASS_BEGIN(GuiButton, GuiObject)
    SLATE_PROP(GuiButton, "AutoButtonColor", GetAutoButtonColor, SetAutoButtonColor)
SLATE_ABSTRACT_CLASS_END(GuiButton, GuiObject, GuiBase2d, Instance)

SLATE_SIGNAL(GuiButton, Activated, Activated)
SLATE_SIGNAL(GuiButton, MouseButton1Click, MouseButton1Click)
SLATE_SIGNAL(GuiButton, MouseButton2Click, MouseButton2Click)