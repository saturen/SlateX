/*
    SlateX - 2026
*/
#pragma once
#include "PVInstance.hpp"
#include "BasePart.hpp"
#include "../Reflection/Reflection.hpp"
#include "../Reflection/PropTraits.hpp"

// Model — a grouping container for multiple BaseParts (and other
// Instances) dat should move/be treated as one rigid unit. Mirrors
// real Roblox's Model : PVInstance shape — GetPivot()/PivotTo() move
// EVERY descendant BasePart together as a rigid group, same as
// PVInstance::TranslateBy already does for a single BasePart, just
// applied across da whole subtree at once.
//
// Model itself has NO physical body of its own — it never shows up in
// PhysicsWorld/Bullet eider, only its descendant BaseParts do
// (individually, unless grouped further via WeldConstraint). Same as
// real Roblox: you cant weld/collide with a Model directly, only with
// its parts.
//
// SIMPLIFICATION vs real Roblox: real Roblox computes a default pivot
// from da model's bounding-box extents when no PrimaryPart is set and
// no pivot was ever explicitly assigned. Dis version just falls back
// to da first BasePart descendant it finds (arbitrary but
// deterministic-ish) — good enough for v1, revisit if bounding-box
// math is ever needed for someting else too (selection gizmos, etc).
class Model : public PVInstance {
public:
    Model() : PVInstance("Model") {}

    // legacy-style anchor part, same idea as real Roblox's
    // PrimaryPart — GetPivot()/PivotTo() use dis part's CFrame as da
    // reference point when it's set
    InstanceRef GetPrimaryPart() const { return m_primaryPart; }
    void        SetPrimaryPart(InstanceRef v) { m_primaryPart = v; NotifyChanged("PrimaryPart"); }

    // --- PVInstance ---
    CFrame GetPivot() const override {
        if (auto Part = std::dynamic_pointer_cast<BasePart>(m_primaryPart))
            return Part->GetCFrame();

        // no PrimaryPart set — fall back to da first BasePart
        // descendant found, see da class comment's SIMPLIFICATION note
        for (auto& Desc : GetDescendants())
            if (auto Part = std::dynamic_pointer_cast<BasePart>(Desc))
                return Part->GetCFrame();

        return CFrame::Identity(); // truly empty Model, nothing to pivot around at all
    }

    void PivotTo(const CFrame& NewPivot) override {
        CFrame OldPivot = GetPivot();
        // how far/how much da pivot itself moved+rotated — applying
        // DIS SAME delta to every descendant part keeps deir relative
        // positions/orientations to EACH OTHER exactly unchanged,
        // which is what "move da whole model rigidly" actually means
        CFrame Delta = NewPivot * OldPivot.Inverse();

        for (auto& Desc : GetDescendants()) {
            auto Part = std::dynamic_pointer_cast<BasePart>(Desc);
            if (!Part) continue;
            Part->SetCFrame(Delta * Part->GetCFrame());
        }
    }

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "Model") return true;
        return PVInstance::IsA(ClassName);
    }

private:
    InstanceRef m_primaryPart;
};

SLATE_CLASS_BEGIN(Model, PVInstance)
    SLATE_PROP(Model, "PrimaryPart", GetPrimaryPart, SetPrimaryPart)
SLATE_CLASS_END(Model, PVInstance, Instance)