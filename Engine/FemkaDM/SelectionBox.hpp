/*
    SlateX - 2026
*/
#pragma once
#include "Instance.hpp"
#include "../Reflection/Reflection.hpp"
#include "../Reflection/PropTraits.hpp"

// SelectionBox — adornment: a bounding outline around Adornee. Pure
// state holder: the actual box is drawn by the Workshop's gizmo layer
// (projected through Renderer's view-proj onto ImGui's foreground draw
// list) — same data/presentation split as Part holding data while
// PartRenderer draws it. Adornee is NOREP for the same reason
// Workspace.CurrentCamera is: per-process editor state, nothing that
// should ever replicate.
class SelectionBox : public Instance {
public:
    SelectionBox() : Instance("SelectionBox") {}

    InstanceRef GetAdornee() const { return m_adornee; }
    void        SetAdornee(InstanceRef v) { m_adornee = v; NotifyChanged("Adornee"); }

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "SelectionBox") return true;
        return Instance::IsA(ClassName);
    }

private:
    InstanceRef m_adornee;
};

SLATE_CLASS_BEGIN(SelectionBox, Instance)
    SLATE_PROP_NOREP(SelectionBox, "Adornee", GetAdornee, SetAdornee)
SLATE_CLASS_END(SelectionBox, Instance)
