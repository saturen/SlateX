/*
    SlateX - 2026
*/
#pragma once
#include "Instance.hpp"
#include "../Reflection/Reflection.hpp"
#include "../Reflection/PropTraits.hpp"

// Handles — adornment: the 3-axis move gizmo drawn on Adornee's pivot.
// Like SelectionBox, it only HOLDS the state; the arrows themselves are
// drawn and interacted with by the Workshop's gizmo layer. Adornee can
// be a single BasePart (moves its Position) or a Model (PivotTo moves
// the whole subtree rigidly). NOREP — same reasoning as SelectionBox.
class Handles : public Instance {
public:
    Handles() : Instance("Handles") {}

    InstanceRef GetAdornee() const { return m_adornee; }
    void        SetAdornee(InstanceRef v) { m_adornee = v; NotifyChanged("Adornee"); }

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "Handles") return true;
        return Instance::IsA(ClassName);
    }

private:
    InstanceRef m_adornee;
};

SLATE_CLASS_BEGIN(Handles, Instance)
    SLATE_PROP_NOREP(Handles, "Adornee", GetAdornee, SetAdornee)
SLATE_CLASS_END(Handles, Instance)
