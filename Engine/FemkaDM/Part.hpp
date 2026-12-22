/*
    SlateX - 2026
*/
#pragma once
#include "BasePart.hpp"
#include "../Reflection/Reflection.hpp"

// Part — da actual thing you get from Instance.new("Part"). BasePart
// itself is currently still creatable too (SLATE_CLASS_END, not da
// abstract macro), but Part is da real intended class name to match
// how Roblox does it — BasePart is da shared base for Part/WedgePart/
// whatever comes later, Part itself has no extra props of its own yet.
class Part : public BasePart {
public:
    Part() : BasePart("Part") {}

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "Part") return true;
        return BasePart::IsA(ClassName);
    }
};

SLATE_CLASS_BEGIN(Part, BasePart)
SLATE_CLASS_END(Part, BasePart, PVInstance, Instance)