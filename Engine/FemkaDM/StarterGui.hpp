/*
    SlateX - 2026
*/
#pragma once
#include "Instance.hpp"
#include "../Reflection/Reflection.hpp"
#include "../Reflection/PropTraits.hpp"

// StarterGui — template container. When CopyOnPlayerJoin is true,
// its children get cloned into every joining player's PlayerGui
// (see Player.hpp's AncestryChanged hook). Service — NOT creatable
// via Instance.new.
class StarterGui : public Instance {
public:
    StarterGui() : Instance("StarterGui") {}

    bool GetCopyOnPlayerJoin() const { return m_copyOnPlayerJoin; }
    void SetCopyOnPlayerJoin(bool v) { m_copyOnPlayerJoin = v; NotifyChanged("CopyOnPlayerJoin"); }

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "StarterGui") return true;
        return Instance::IsA(ClassName);
    }

private:
    bool m_copyOnPlayerJoin = true;
};

SLATE_CLASS_BEGIN(StarterGui, Instance)
    SLATE_PROP(StarterGui, "CopyOnPlayerJoin", GetCopyOnPlayerJoin, SetCopyOnPlayerJoin)
SLATE_NON_CREATABLE(StarterGui, Instance)
