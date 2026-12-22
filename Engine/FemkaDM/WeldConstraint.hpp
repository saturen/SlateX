/*
    SlateX - 2026
*/
#pragma once
#include "Instance.hpp"
#include "RenderableRegistry.hpp"
#include "../Reflection/Reflection.hpp"
#include "../Reflection/PropTraits.hpp"

// WeldConstraint — rigidly locks Part1 to Part0 at whatever deir
// relative pose happens to be at da moment BOF are set AND Enabled is
// true (matches real Roblox exactly — da offset is captured live, not
// a fixed design-time value; re-enabling after being disabled, or
// reassigning eider Part, re-captures a FRESH offset from da current
// poses). No CFrame/pivot of its own — a WeldConstraint is a pure
// logical link, same as real Roblox (Instance, not PVInstance).
//
// Dis class itself is just da data (Part0/Part1/Enabled) — actually
// CREATING/DESTROYING da underlying Bullet constraint, and capturing
// da relative offset, is PhysicsWorld's job (see PhysicsWorld::SyncWeld),
// same separation as BasePart not knowing how to render or simulate
// itself eider. PhysicsService walks for WeldConstraint instances
// every tick same as it does for BaseParts.
//
// KNOWN LIMITATION: a weld where eider Part0 or Part1 is a REMOTE
// (not-locally-owned) body will fight against dat body's teleport-based
// network sync (see PhysicsWorld's remote-body interpolation) — welds
// involving only LOCALLY-OWNED and/or Anchored parts are da only
// combination fully supported for v1.
class WeldConstraint : public Instance {
public:
    WeldConstraint() : Instance("WeldConstraint") {}

    InstanceRef GetPart0() const { return m_part0; }
    void        SetPart0(InstanceRef v) { m_part0 = v; NotifyChanged("Part0"); }

    InstanceRef GetPart1() const { return m_part1; }
    void        SetPart1(InstanceRef v) { m_part1 = v; NotifyChanged("Part1"); }

    bool GetEnabled() const { return m_enabled; }
    void SetEnabled(bool v) { m_enabled = v; NotifyChanged("Enabled"); }

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "WeldConstraint") return true;
        return Instance::IsA(ClassName);
    }

public:
    ~WeldConstraint() override {
        if (m_regIndex != RenderableRegistry::kInvalid)
            RenderableRegistry::Get().Remove(RenderableType::Weld, this, m_regIndex);
    }

protected:
    void OnWorkspaceEnter() override { RenderableRegistry::Get().Add(RenderableType::Weld, this, m_regIndex); }
    void OnWorkspaceLeave() override { RenderableRegistry::Get().Remove(RenderableType::Weld, this, m_regIndex); }
    uint32_t m_regIndex = RenderableRegistry::kInvalid;

private:
    InstanceRef m_part0;
    InstanceRef m_part1;
    bool        m_enabled = true;
};

SLATE_CLASS_BEGIN(WeldConstraint, Instance)
    SLATE_PROP(WeldConstraint, "Part0",   GetPart0,   SetPart0)
    SLATE_PROP(WeldConstraint, "Part1",   GetPart1,   SetPart1)
    SLATE_PROP(WeldConstraint, "Enabled", GetEnabled, SetEnabled)
SLATE_CLASS_END(WeldConstraint, Instance)