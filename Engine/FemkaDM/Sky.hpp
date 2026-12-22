/*
    SlateX - 2026
*/
#pragma once
#include "Instance.hpp"
#include "../Math/Vector3.hpp"
#include "../Reflection/Reflection.hpp"
#include "../Reflection/PropTraits.hpp"

// Sky — matches real Roblox's class of da same name
// (https://robloxapi.github.io/ref/class/Sky.html). NOT a default
// service — a normal creatable Instance a script parents under
// game.Lighting, same as real Roblox. Trimmed to da classic
// ContentId-style skybox properties (SkyboxUp/Dn/Lf/Rt/Ft/Bk) —
// skipping da newer (2025+) Skybox*Content duplicates, dey're part of
// a separate Content-type migration we dont need here
class Sky : public Instance {
public:
    Sky() : Instance("Sky") {}

    // panorama mode — ONE equirectangular texture instead of 6
    // separate cube faces. Takes priority over SkyboxUp/Dn/Lf/Rt/Ft/Bk
    // when true (renderer checks dis first)
    bool GetUsePanorama() const { return m_usePanorama; }
    void SetUsePanorama(bool v) { m_usePanorama = v; NotifyChanged("UsePanorama"); }

    std::string GetSkyPanoramaId() const { return m_skyPanoramaId; }
    void SetSkyPanoramaId(std::string v) { m_skyPanoramaId = std::move(v); NotifyChanged("SkyPanoramaId"); }

    std::string GetSkyboxUp() const { return m_skyboxUp; }
    void SetSkyboxUp(std::string v) { m_skyboxUp = std::move(v); NotifyChanged("SkyboxUp"); }

    std::string GetSkyboxDn() const { return m_skyboxDn; }
    void SetSkyboxDn(std::string v) { m_skyboxDn = std::move(v); NotifyChanged("SkyboxDn"); }

    std::string GetSkyboxLf() const { return m_skyboxLf; }
    void SetSkyboxLf(std::string v) { m_skyboxLf = std::move(v); NotifyChanged("SkyboxLf"); }

    std::string GetSkyboxRt() const { return m_skyboxRt; }
    void SetSkyboxRt(std::string v) { m_skyboxRt = std::move(v); NotifyChanged("SkyboxRt"); }

    std::string GetSkyboxFt() const { return m_skyboxFt; }
    void SetSkyboxFt(std::string v) { m_skyboxFt = std::move(v); NotifyChanged("SkyboxFt"); }

    std::string GetSkyboxBk() const { return m_skyboxBk; }
    void SetSkyboxBk(std::string v) { m_skyboxBk = std::move(v); NotifyChanged("SkyboxBk"); }

    // degrees, XYZ order, but applied Y-first — see real Roblox's own
    // doc comment on dis property for da exact composition order,
    // matters once we actually implement rotating da rendered skybox
    Vector3 GetSkyboxOrientation() const { return m_skyboxOrientation; }
    void SetSkyboxOrientation(Vector3 v) { m_skyboxOrientation = v; NotifyChanged("SkyboxOrientation"); }

    bool GetCelestialBodiesShown() const { return m_celestialBodiesShown; }
    void SetCelestialBodiesShown(bool v) { m_celestialBodiesShown = v; NotifyChanged("CelestialBodiesShown"); }

    int GetStarCount() const { return m_starCount; }
    void SetStarCount(int v) { m_starCount = v; NotifyChanged("StarCount"); }

    float GetMoonAngularSize() const { return m_moonAngularSize; }
    void SetMoonAngularSize(float v) { m_moonAngularSize = v; NotifyChanged("MoonAngularSize"); }

    std::string GetMoonTextureId() const { return m_moonTextureId; }
    void SetMoonTextureId(std::string v) { m_moonTextureId = std::move(v); NotifyChanged("MoonTextureId"); }

    float GetSunAngularSize() const { return m_sunAngularSize; }
    void SetSunAngularSize(float v) { m_sunAngularSize = v; NotifyChanged("SunAngularSize"); }

    std::string GetSunTextureId() const { return m_sunTextureId; }
    void SetSunTextureId(std::string v) { m_sunTextureId = std::move(v); NotifyChanged("SunTextureId"); }

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "Sky") return true;
        return Instance::IsA(ClassName);
    }

private:
    bool        m_usePanorama = true;
    std::string m_skyPanoramaId;

    std::string m_skyboxUp, m_skyboxDn, m_skyboxLf, m_skyboxRt, m_skyboxFt, m_skyboxBk;
    Vector3 m_skyboxOrientation{0.f, 0.f, 0.f};

    // defaults match real Roblox's own historical values exactly (see
    // fetched docs) — CelestialBodiesShown=true in particular fits da
    // "early Roblox" feel dis whole Sky object is going for
    bool        m_celestialBodiesShown = true;
    int         m_starCount = 3000;
    float       m_moonAngularSize = 11.f;
    std::string m_moonTextureId = "textures/sky/moon.jpg";
    float       m_sunAngularSize = 21.f;
    std::string m_sunTextureId = "textures/sky/sun.jpg";
};

SLATE_CLASS_BEGIN(Sky, Instance)
    SLATE_PROP(Sky, "UsePanorama",         GetUsePanorama,         SetUsePanorama)
    SLATE_PROP(Sky, "SkyPanoramaId",       GetSkyPanoramaId,       SetSkyPanoramaId)
    SLATE_PROP(Sky, "SkyboxUp",            GetSkyboxUp,            SetSkyboxUp)
    SLATE_PROP(Sky, "SkyboxDn",            GetSkyboxDn,            SetSkyboxDn)
    SLATE_PROP(Sky, "SkyboxLf",            GetSkyboxLf,            SetSkyboxLf)
    SLATE_PROP(Sky, "SkyboxRt",            GetSkyboxRt,            SetSkyboxRt)
    SLATE_PROP(Sky, "SkyboxFt",            GetSkyboxFt,            SetSkyboxFt)
    SLATE_PROP(Sky, "SkyboxBk",            GetSkyboxBk,            SetSkyboxBk)
    SLATE_PROP(Sky, "SkyboxOrientation",   GetSkyboxOrientation,   SetSkyboxOrientation)
    SLATE_PROP(Sky, "CelestialBodiesShown",GetCelestialBodiesShown,SetCelestialBodiesShown)
    SLATE_PROP(Sky, "StarCount",           GetStarCount,           SetStarCount)
    SLATE_PROP(Sky, "MoonAngularSize",     GetMoonAngularSize,     SetMoonAngularSize)
    SLATE_PROP(Sky, "MoonTextureId",       GetMoonTextureId,       SetMoonTextureId)
    SLATE_PROP(Sky, "SunAngularSize",      GetSunAngularSize,      SetSunAngularSize)
    SLATE_PROP(Sky, "SunTextureId",        GetSunTextureId,        SetSunTextureId)
SLATE_CLASS_END(Sky, Instance)