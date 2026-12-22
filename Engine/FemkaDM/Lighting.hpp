/*
    SlateX - 2026
*/
#pragma once
#include "Instance.hpp"
#include "../Math/Vector3.hpp"
#include "../Math/Color3.hpp"
#include "../Reflection/Reflection.hpp"
#include "../Reflection/PropTraits.hpp"
#include <cmath>
#include <algorithm>

// Lighting — used to be a bare Instance (see DataModel.cpp's own
// comment on which default services got a real type). Trimmed to da
// subset dat actually drives rendering right now: Ambient/
// OutdoorAmbient/Brightness/ClockTime/GeographicLatitude/Fog*.
// FogColor/FogStart/FogEnd feed into da Part shader's fog blend,
// see PartRenderer.cpp
class Lighting : public Instance {
public:
    Lighting() : Instance("Lighting") {}

    Color3 GetAmbient() const { return m_ambient; }
    void   SetAmbient(Color3 v) { m_ambient = v; NotifyChanged("Ambient"); }

    Color3 GetOutdoorAmbient() const { return m_outdoorAmbient; }
    void   SetOutdoorAmbient(Color3 v) { m_outdoorAmbient = v; NotifyChanged("OutdoorAmbient"); }

    float GetBrightness() const { return m_brightness; }
    void  SetBrightness(float v) { m_brightness = v; NotifyChanged("Brightness"); }

    float GetClockTime() const { return m_clockTime; }
    void  SetClockTime(float v) { m_clockTime = v; NotifyChanged("ClockTime"); }

    float GetGeographicLatitude() const { return m_geographicLatitude; }
    void  SetGeographicLatitude(float v) { m_geographicLatitude = v; NotifyChanged("GeographicLatitude"); }

    Color3 GetFogColor() const { return m_fogColor; }
    void   SetFogColor(Color3 v) { m_fogColor = v; NotifyChanged("FogColor"); }

    float GetFogStart() const { return m_fogStart; }
    void  SetFogStart(float v) { m_fogStart = v; NotifyChanged("FogStart"); }

    float GetFogEnd() const { return m_fogEnd; }
    void  SetFogEnd(float v) { m_fogEnd = v; NotifyChanged("FogEnd"); }

    // procedural sun direction from ClockTime + GeographicLatitude —
    // real Roblox's actual internal formula for dis isnt public/
    // documented anywhere, dis is our OWN reasonable approximation:
    // sun rises on one horizon, arcs overhead near noon (peak height
    // depends on latitude — higher latitude = lower max sun angle,
    // matches real-world seasons/geography intuition), sets on da
    // opposite horizon, dips below at night
    // returns da direction light TRAVELS (down-ish during day), NOT
    // da direction toward da sun — matches da OLD hardcoded uLightDir
    // constant's own convention (-0.5,-1.0,-0.3), which every consumer
    // (PartRenderer's shader negates it back to "toward light" for da
    // diffuse dot product, ShadowMapRenderer subtracts it from da
    // camera to place da light's own "eye") already assumes
    Vector3 GetSunDirection() const {
        constexpr float PI = 3.14159265359f;
        float Phase = (m_clockTime / 24.f) * 2.f * PI - PI * 0.5f;
        float MaxElevation = (90.f - std::fabs(m_geographicLatitude)) * PI / 180.f;
        float Elevation = std::sin(Phase) * MaxElevation;

        float X = std::cos(Elevation) * std::cos(Phase);
        float Y = std::sin(Elevation);
        float Z = std::cos(Elevation) * std::sin(Phase);
        Vector3 ToSun = Vector3(X, Y, Z).Normalized();
        return Vector3(-ToSun.X, -ToSun.Y, -ToSun.Z);
    }

    // 0 at deep night, 1 at full day, smooth ramp around dawn/dusk
    // instead of a hard on/off flip — used to darken da rendered sky
    // AND (see PartRenderer.cpp) fade out da sun's diffuse contribution
    float GetDayFactor() const {
        // GetSunDirection() now returns da "light travels dis way"
        // vector (negative Y during day) — negate back to "how high
        // up is da sun" for dis specific calculation
        float SunHeight = -GetSunDirection().Y;
        return std::clamp((SunHeight + 0.2f) / 0.5f, 0.f, 1.f);
    }

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "Lighting") return true;
        return Instance::IsA(ClassName);
    }

private:
    Color3 m_ambient{0.3f, 0.3f, 0.35f};
    Color3 m_outdoorAmbient{0.4f, 0.4f, 0.45f};
    float  m_brightness = 1.f; // matches gen1's own default — Brightness now only scales diffuse (see default.glsl), not da whole ambient+diffuse sum, so 2.0 isnt needed to look "bright" anymore
    float  m_clockTime = 14.f;
    float  m_geographicLatitude = 41.733f;
    Color3 m_fogColor{0.75f, 0.75f, 0.75f};
    float  m_fogStart = 0.f;
    float  m_fogEnd = 100000.f; // effectively off by default
};

SLATE_CLASS_BEGIN(Lighting, Instance)
    SLATE_PROP(Lighting, "Ambient",             GetAmbient,             SetAmbient)
    SLATE_PROP(Lighting, "OutdoorAmbient",      GetOutdoorAmbient,      SetOutdoorAmbient)
    SLATE_PROP(Lighting, "Brightness",          GetBrightness,          SetBrightness)
    SLATE_PROP(Lighting, "ClockTime",           GetClockTime,           SetClockTime)
    SLATE_PROP(Lighting, "GeographicLatitude",  GetGeographicLatitude,  SetGeographicLatitude)
    SLATE_PROP(Lighting, "FogColor",            GetFogColor,            SetFogColor)
    SLATE_PROP(Lighting, "FogStart",            GetFogStart,            SetFogStart)
    SLATE_PROP(Lighting, "FogEnd",              GetFogEnd,              SetFogEnd)
SLATE_NON_CREATABLE(Lighting, Instance)