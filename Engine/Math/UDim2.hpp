/*
    SlateX - 2026
*/
#pragma once
#include "UDim.hpp"
#include "Vector2.hpp"
#include <string>
#include <sol/sol.hpp>
#include "../Reflection/CTypeRegistry.hpp"

#ifdef _WIN32
#define ENGINE_API __declspec(dllexport)
#else
#define ENGINE_API
#endif

// UDim2 — pair of UDims, X and Y axes. Used for GuiObject.Position and
// .Size, exactly da same shape as real Roblox's UDim2.
struct ENGINE_API UDim2 {
    UDim X;
    UDim Y;

    UDim2() = default;
    UDim2(UDim x, UDim y) : X(x), Y(y) {}
    UDim2(float xScale, float xOffset, float yScale, float yOffset)
        : X(xScale, xOffset), Y(yScale, yOffset) {}

    UDim2 operator+(const UDim2& o) const { return UDim2(X+o.X, Y+o.Y); }
    UDim2 operator-(const UDim2& o) const { return UDim2(X-o.X, Y-o.Y); }
    UDim2 operator-()               const { return UDim2(-X, -Y); }

    bool operator==(const UDim2& o) const {
        return X == o.X && Y == o.Y;
    }

    std::string ToString() const {
        return "UDim2(" + std::to_string(X.Scale) + ", " + std::to_string(X.Offset) + ", "
                         + std::to_string(Y.Scale) + ", " + std::to_string(Y.Offset) + ")";
    }

    // resolves dis UDim2 against a parent's absolute pixel size — what
    // actually turns "0.5 scale + 10 offset" into a real pixel number.
    // lives here (not on GuiObject) since it's pure data transformation,
    // no Instance-tree knowledge needed
    Vector2 Resolve(Vector2 parentAbsoluteSize) const {
        return Vector2(
            X.Scale * parentAbsoluteSize.X + X.Offset,
            Y.Scale * parentAbsoluteSize.Y + Y.Offset
        );
    }

    static UDim2 FromScale(float xScale, float yScale)   { return UDim2(xScale, 0.f, yScale, 0.f); }
    static UDim2 FromOffset(float xOffset, float yOffset) { return UDim2(0.f, xOffset, 0.f, yOffset); }
};

// UDim2.new(x, y) takes two UDims directly, UDim2.new(xScale, xOffset,
// yScale, yOffset) is da common 4-number shorthand — bof real Roblox
// constructors, sol::constructors picks da right overload based on
// arg count/types automatically
// Priority 10 (not da default 0 every oder CType uses) — see
// CTypeRegistry.hpp's SLATE_CTYPE_BEGIN_PRI comment: UDim2 userdata
// can give sol2's V.is<UDim>() a false positive due to similar memory
// layout, so dis MUST get checked before plain UDim in typeof(),
// regardless of which header's static initializer happens to run first
SLATE_CTYPE_BEGIN_PRI(UDim2, "UDim2", 10)
    Lua.new_usertype<UDim2>("UDim2",
        sol::constructors<UDim2(), UDim2(UDim, UDim), UDim2(float, float, float, float)>(),
        "X", &UDim2::X,
        "Y", &UDim2::Y,
        "Resolve", &UDim2::Resolve,
        sol::meta_function::addition,    &UDim2::operator+,
        sol::meta_function::subtraction, static_cast<UDim2(UDim2::*)(const UDim2&) const>(&UDim2::operator-),
        sol::meta_function::unary_minus, static_cast<UDim2(UDim2::*)() const>(&UDim2::operator-),
        sol::meta_function::equal_to,    &UDim2::operator==,
        sol::meta_function::to_string,   &UDim2::ToString
    );
    sol::table UDim2Tbl = Lua["UDim2"];
    UDim2Tbl.set_function("fromScale",  &UDim2::FromScale);
    UDim2Tbl.set_function("fromOffset", &UDim2::FromOffset);
SLATE_CTYPE_END()