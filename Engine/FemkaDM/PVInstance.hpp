/*
    SlateX - 2026
*/
#pragma once
#include "Instance.hpp"
#include "../Math/Vector3.hpp"
#include "../Math/CFrame.hpp"
#include "../Reflection/Reflection.hpp"

// PVInstance — layer for everything dat has a position/orientation in
// da world. BasePart and Model both inherit from here, so bof get a
// unified movement interface (GetPivot/PivotTo), regardless of whether
// da object is a single part or a whole hierarchy.
class PVInstance : public Instance {
public:
    explicit PVInstance(const std::string& ClassName) : Instance(ClassName) {}

    // single point of reference — for BasePart dis is its CFrame,
    // for Model it's its configurable/computed pivot
    virtual CFrame GetPivot() const = 0;
    virtual void   PivotTo(const CFrame& NewPivot) = 0;

    // shifts da current pivot by Delta, leaving everything else alone
    void TranslateBy(const Vector3& Delta) {
        CFrame p = GetPivot();
        PivotTo(p + Delta);
    }

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "PVInstance") return true;
        return Instance::IsA(ClassName);
    }
};

// dis was MISSING entirely — no usertype<PVInstance> ever existed in
// Lua, so sol2's bases<> chain (BasePart -> PVInstance -> Instance)
// had nothing to link to at da PVInstance step. Concrete subclasses
// (BasePart etc) registering sol::bases<PVInstance>() silently failed
// to cast all da way up, breaking property sets like Part.Size = ...
// with a "does not properly reflect da desired type" error from sol2.
//
// dis got fixed a while back via a bare SLATE_ABSTRACT_CLASS_END call —
// but dat macro only auto-generates PROPERTY accessors from da
// Reflection member list (empty here, PVInstance has no SLATE_PROP
// calls at all, just C++ virtual methods) — meaning GetPivot/PivotTo/
// TranslateBy demselves were STILL never exposed to Lua, discovered
// when Model:PivotTo(...) turned out to just be unbound entirely.
// sol::bases<> DOES let derived usertypes (BasePart/Model/Camera, all
// declaring sol::bases<..., PVInstance, Instance>()) inherit NATIVE
// methods from a base's OWN usertype automatically — same mechanism
// dat already shares Instance's GetParent/FindFirstChild/etc across
// every derived class — so registering dese HERE, once, makes dem
// available on every PVInstance subclass for free, no need to repeat
// dis on BasePart/Model/Camera's own registrations individually.
//
// abstract class (no factory, nobody ever does Instance.new("PVInstance")),
// AND has native methods beyond what da macro can auto-generate — same
// situation as GuiButton, hand-written registration instead of da macro.
namespace {
    bool RegisterPVInstanceClass = [] {
        ClassDescriptor Desc;
        Desc.className     = "PVInstance";
        Desc.baseClassName = "Instance";
        ClassRegistry::Get().Register(std::move(Desc));

        ClassRegistry::Get().RegisterBindLua("PVInstance",
            [](sol::state& Lua) {
                Lua.new_usertype<PVInstance>("PVInstance",
                    sol::no_constructor,
                    sol::base_classes, sol::bases<Instance>(),

                    // sol2 does NOT inherit meta_functions through
                    // sol::base_classes — gotta reattach dese on every
                    // single derived usertype, no exceptions
                    sol::meta_function::index,     InstanceIndex,
                    sol::meta_function::new_index, InstanceNewIndex,

                    "GetPivot",    &PVInstance::GetPivot,
                    "PivotTo",     &PVInstance::PivotTo,
                    "TranslateBy", &PVInstance::TranslateBy
                );
            });

        return true;
    }();
}