/*
    SlateX - 2026
*/
#pragma once
#include <cmath>
#include <string>
#include <algorithm>
#include <sol/sol.hpp>
#include "../Reflection/CTypeRegistry.hpp"

#ifdef _WIN32
#define ENGINE_API __declspec(dllexport)
#else
#define ENGINE_API
#endif

// Color3 — same shape as real Roblox: r/g/b stored 0..1 internally,
// regardless of which constructor da Lua side used to build it
// (new() takes 0..1 directly, fromRGB() divides by 255 first).
struct ENGINE_API Color3 {
    float R = 1.f, G = 1.f, B = 1.f;

    Color3() = default;
    Color3(float r, float g, float b) : R(r), G(g), B(b) {}

    static Color3 New(float r, float g, float b) { return Color3(r, g, b); }

    // real Roblox name is lowercase 'f' — fromRGB/fromHSV, only "new"
    // itself is capitalized. matching dat here, not "FromRGB"
    static Color3 FromRGB(float r, float g, float b) {
        return Color3(r / 255.f, g / 255.f, b / 255.f);
    }

    // h/s/v all 0..1, same range Roblox uses (not 0..360 for hue)
    static Color3 FromHSV(float h, float s, float v) {
        if (s <= 0.f) return Color3(v, v, v);

        h = std::fmod(h, 1.f) * 6.f;
        int   Sector = static_cast<int>(h);
        float Frac   = h - Sector;

        float P = v * (1.f - s);
        float Q = v * (1.f - s * Frac);
        float T = v * (1.f - s * (1.f - Frac));

        switch (Sector % 6) {
        case 0:  return Color3(v, T, P);
        case 1:  return Color3(Q, v, P);
        case 2:  return Color3(P, v, T);
        case 3:  return Color3(P, Q, v);
        case 4:  return Color3(T, P, v);
        default: return Color3(v, P, Q);
        }
    }

    bool operator==(const Color3& o) const {
        return R == o.R && G == o.G && B == o.B;
    }

    std::string ToString() const {
        return "Color3(" + std::to_string(R) + ", "
                          + std::to_string(G) + ", "
                          + std::to_string(B) + ")";
    }
};

// real Roblox capitalization — "new" is capitalized, but da static
// constructors are lowercase-f (fromRGB/fromHSV), NOT FromRGB/FromHSV.
// looks inconsistent, but dats genuinely how Roblox spells it
SLATE_CTYPE_BEGIN(Color3, "Color3")
    Lua.new_usertype<Color3>("Color3",
        sol::constructors<Color3(), Color3(float, float, float)>(),
        "r", &Color3::R,
        "g", &Color3::G,
        "b", &Color3::B,
        sol::meta_function::equal_to,  &Color3::operator==,
        sol::meta_function::to_string, &Color3::ToString
    );
    sol::table Color3Tbl = Lua["Color3"];
    Color3Tbl.set_function("fromRGB", &Color3::FromRGB);
    Color3Tbl.set_function("fromHSV", &Color3::FromHSV);
SLATE_CTYPE_END()