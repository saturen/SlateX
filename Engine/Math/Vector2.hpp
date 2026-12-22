/*
    SlateX - 2026
    All rights belong to someone idk lol
*/
#pragma once
#include <cmath>
#include <string>
#include <sol/sol.hpp>
#include "../Reflection/CTypeRegistry.hpp"

#ifdef _WIN32
#define ENGINE_API __declspec(dllexport)
#else
#define ENGINE_API
#endif

struct ENGINE_API Vector2 {
    float X = 0, Y = 0;

    Vector2() = default;
    Vector2(float x, float y) : X(x), Y(y) {}

    // --- math ---
    Vector2 operator+(const Vector2& o) const { return {X+o.X, Y+o.Y}; }
    Vector2 operator-(const Vector2& o) const { return {X-o.X, Y-o.Y}; }
    Vector2 operator*(const Vector2& o) const { return {X*o.X, Y*o.Y}; }
    Vector2 operator/(const Vector2& o) const { return {X/o.X, Y/o.Y}; }
    Vector2 operator*(float s)          const { return {X*s,   Y*s  }; }
    Vector2 operator/(float s)          const { return {X/s,   Y/s  }; }
    Vector2 operator-()                 const { return {-X,    -Y   }; }

    bool operator==(const Vector2& o) const {
        return X == o.X && Y == o.Y;
    }

    // --- Methods ---
    float Magnitude() const {
        return std::sqrt(X*X + Y*Y);
    }

    Vector2 Normalized() const {
        float m = Magnitude();
        if (m < 1e-6f) return {0, 0};
        return {X/m, Y/m};
    }

    float Dot(const Vector2& o) const {
        return X*o.X + Y*o.Y;
    }

    float Distance(const Vector2& o) const {
        return (*this - o).Magnitude();
    }

    std::string ToString() const {
        return "Vector2(" + std::to_string(X) + ", " + std::to_string(Y) + ")";
    }

    // --- variables ---
    static Vector2 Zero()  { return {0, 0}; }
    static Vector2 One()   { return {1, 1}; }
};

// scaler * Vector2
inline Vector2 operator*(float s, const Vector2& v) {
    return {s*v.X, s*v.Y};
}

SLATE_CTYPE_BEGIN(Vector2, "Vector2")
    Lua.new_usertype<Vector2>("Vector2",
        sol::constructors<Vector2(), Vector2(float, float)>(),
        "X", &Vector2::X,
        "Y", &Vector2::Y,
        "Magnitude",  &Vector2::Magnitude,
        "Normalized", &Vector2::Normalized,
        "Dot",        &Vector2::Dot,
        sol::meta_function::addition,       &Vector2::operator+,
        sol::meta_function::subtraction,    static_cast<Vector2(Vector2::*)(const Vector2&) const>(&Vector2::operator-),
        sol::meta_function::unary_minus,    static_cast<Vector2(Vector2::*)() const>(&Vector2::operator-),
        sol::meta_function::multiplication, sol::overload(
            static_cast<Vector2(Vector2::*)(const Vector2&) const>(&Vector2::operator*),
            static_cast<Vector2(Vector2::*)(float) const>(&Vector2::operator*)
        ),
        sol::meta_function::division, sol::overload(
            static_cast<Vector2(Vector2::*)(const Vector2&) const>(&Vector2::operator/),
            static_cast<Vector2(Vector2::*)(float) const>(&Vector2::operator/)
        ),
        sol::meta_function::equal_to,       &Vector2::operator==,
        sol::meta_function::to_string,      &Vector2::ToString,
        "zero", &Vector2::Zero,
        "one",  &Vector2::One
    );
SLATE_CTYPE_END()