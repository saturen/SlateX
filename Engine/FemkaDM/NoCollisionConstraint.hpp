/*
    SlateX - 2026
*/
#pragma once
#include "Instance.hpp"
#include "RenderableRegistry.hpp"
#include "../Reflection/Reflection.hpp"
#include "../Reflection/PropTraits.hpp"

// NoCollisionConstraint — Part0/Part1 simply never collide wif each
// oder, physically, for as long as dis is Enabled. No offset/pivot/
// pose capture at all (unlike WeldConstraint) — dis doesnt hold
// anyting togeder or lock any relative position, it PURELY disables
// contact response between exactly dese two bodies, regardless of
// wedder dey're independently simulated rigidBodies, absorbed into
// da SAME compound, or one's a character's ghost.
//
// Real motivating case: two CanCollide=true parts dat are SUPPOSED to
// touch/overlap (like a welded rig's Torso sitting exactly where
// RootPart is) can briefly exist as TWO SEPARATE, independently-
// simulated rigidBodies for a moment — before SyncWeldedAssemblies
// ever gets a chance to merge dem into one compound, or during any
// oder transient re-classification window (see PhysicsWorld.hpp's
// notes on m_clusterWasCharacter for anoder example of dis kind of
// race). If bof happen to fully overlap in space during dat window,
// Bullet's normal collision response tries to violently push dem
// apart — da EXACT same class of explosion da compound-assembly
// rework fixed for da STEADY-STATE case, just now for da TRANSIENT
// one. WeldConstraint automatically creates one of dese under da hood
// for its own Part0/Part1 pair (see PhysicsWorld::SyncNoCollisions) —
// its NOT exposed as a separate DataModel Instance for dat automatic
// case, purely internal bookkeeping. Dis class is for scripts dat
// want da SAME "never collide" behavior widout implying a weld at all
// (two independently-moving parts dat just shouldnt push each oder
// around, e.g. a vehicle's separate wheel colliders vs its own chassis)
class NoCollisionConstraint : public Instance {
public:
    NoCollisionConstraint() : Instance("NoCollisionConstraint") {}

    InstanceRef GetPart0() const { return m_part0; }
    void        SetPart0(InstanceRef v) { m_part0 = v; NotifyChanged("Part0"); }

    InstanceRef GetPart1() const { return m_part1; }
    void        SetPart1(InstanceRef v) { m_part1 = v; NotifyChanged("Part1"); }

    bool GetEnabled() const { return m_enabled; }
    void SetEnabled(bool v) { m_enabled = v; NotifyChanged("Enabled"); }

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "NoCollisionConstraint") return true;
        return Instance::IsA(ClassName);
    }

public:
    ~NoCollisionConstraint() override {
        if (m_regIndex != RenderableRegistry::kInvalid)
            RenderableRegistry::Get().Remove(RenderableType::NoCollision, this, m_regIndex);
    }

protected:
    void OnWorkspaceEnter() override { RenderableRegistry::Get().Add(RenderableType::NoCollision, this, m_regIndex); }
    void OnWorkspaceLeave() override { RenderableRegistry::Get().Remove(RenderableType::NoCollision, this, m_regIndex); }
    uint32_t m_regIndex = RenderableRegistry::kInvalid;

private:
    InstanceRef m_part0;
    InstanceRef m_part1;
    bool        m_enabled = true;
};

SLATE_CLASS_BEGIN(NoCollisionConstraint, Instance)
    SLATE_PROP(NoCollisionConstraint, "Part0",   GetPart0,   SetPart0)
    SLATE_PROP(NoCollisionConstraint, "Part1",   GetPart1,   SetPart1)
    SLATE_PROP(NoCollisionConstraint, "Enabled", GetEnabled, SetEnabled)
SLATE_CLASS_END(NoCollisionConstraint, Instance)