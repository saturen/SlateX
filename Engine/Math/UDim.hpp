/*
    SlateX - 2026
*/
#pragma once
#include <string>
#include <sol/sol.hpp>
#include "../Reflection/CTypeRegistry.hpp"

#ifdef _WIN32
#define ENGINE_API __declspec(dllexport)
#else
#define ENGINE_API
#endif

// UDim — single axis "scale fraction of parent + fixed pixel offset",
// same shape as real Roblox. Scale is 0..1 (usually), Offset is whole
// pixels — added together at resolve-time (AbsoluteSize-dependent),
// dat resolve step lives on da GuiObject side, not here, dis struct is
// just da raw data + arithmetic.
struct ENGINE_API UDim {
    float Scale  = 0.f;
    float Offset = 0.f; // real Roblox stores dis as int, but float math
                         // composes cleaner (+ operator, no truncation
                         // surprises) and nobody's gonna type 0.5px anyway

    UDim() = default;
    UDim(float scale, float offset) : Scale(scale), Offset(offset) {}

    UDim operator+(const UDim& o) const { return {Scale+o.Scale, Offset+o.Offset}; }
    UDim operator-(const UDim& o) const { return {Scale-o.Scale, Offset-o.Offset}; }
    UDim operator-()              const { return {-Scale, -Offset}; }

    bool operator==(const UDim& o) const {
        return Scale == o.Scale && Offset == o.Offset;
    }

    std::string ToString() const {
        return "UDim(" + std::to_string(Scale) + ", " + std::to_string(Offset) + ")";
    }
};

SLATE_CTYPE_BEGIN(UDim, "UDim")
    Lua.new_usertype<UDim>("UDim",
        sol::constructors<UDim(), UDim(float, float)>(),
        "Scale",  &UDim::Scale,
        "Offset", &UDim::Offset,
        sol::meta_function::addition,    &UDim::operator+,
        sol::meta_function::subtraction, static_cast<UDim(UDim::*)(const UDim&) const>(&UDim::operator-),
        sol::meta_function::unary_minus, static_cast<UDim(UDim::*)() const>(&UDim::operator-),
        sol::meta_function::equal_to,    &UDim::operator==,
        sol::meta_function::to_string,   &UDim::ToString
    );
SLATE_CTYPE_END()