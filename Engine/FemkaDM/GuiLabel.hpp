/*
    SlateX - 2026
*/
#pragma once
#include "GuiObject.hpp"
#include "../Reflection/Reflection.hpp"

// GuiLabel — abstract base shared by TextLabel and (eventually)
// ImageLabel. Real Roblox's GuiLabel itself adds nothing — it's purely
// a marker class dat groups da two togeder. Keeping it as a real C++
// class anyway (not just skipping straight to TextLabel : GuiObject)
// so da bases<> chain matches real Roblox's IsA() hierarchy exactly —
// `label:IsA("GuiLabel")` should work da same way it does dere.
class GuiLabel : public GuiObject {
public:
    explicit GuiLabel(const std::string& ClassName) : GuiObject(ClassName) {}

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "GuiLabel") return true;
        return GuiObject::IsA(ClassName);
    }
};

SLATE_CLASS_BEGIN(GuiLabel, GuiObject)
SLATE_ABSTRACT_CLASS_END(GuiLabel, GuiObject, GuiBase2d, Instance)