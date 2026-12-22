/*
    SlateX - 2026
*/
#pragma once
#include "PVInstance.hpp"
#include "../Reflection/Reflection.hpp"
#include "../Reflection/PropTraits.hpp"
#include "../Reflection/EnumRegistry.hpp"

// Camera — defines a view of da 3D world, mirrors Workspace.CurrentCamera
// from real Roblox (https://robloxapi.github.io/ref/class/Camera.html).
//
// real Roblox moved Camera's superclass from Instance to PVInstance in
// 2025 (see history on da page above) — matching dat here too.
//
// CameraType picks WHICH update logic actually drives dis Camera's
// CFrame every frame — see Rendering/CameraController.cpp, dis class
// itself just holds da data (CFrame/FieldOfView/CameraSubject/
// CameraType), same separation as Part not knowing how to render
// itself, PartRenderer does dat externally. Da three types:
//
//   FreeCam (0) — flies independently of CameraSubject (WASD + Space/
//   LeftCtrl move, RMB held to look around, scroll changes fly speed).
//   CameraSubject is ignored entirely for dis type.
//
//   Custom (1) — orbits CameraSubject at a scroll-adjustable distance.
//   RMB held to orbit, released just leaves da camera parked at its
//   current angle/distance while still tracking da subject's position.
//
//   Fixed (2) — nailed to CameraSubject, zero user control. Sits
//   exactly 5 studs behind da subject (along its OWN LookVector, i.e.
//   "watching its back") and matches da subject's rotation exactly.
class Camera : public PVInstance {
public:
    enum class CameraTypeEnum : int {
        FreeCam = 0,
        Custom  = 1,
        Fixed   = 2,
    };

    Camera() : PVInstance("Camera") {}

    CFrame GetCFrame() const { return m_cframe; }
    void   SetCFrame(CFrame v) { m_cframe = v; NotifyChanged("CFrame"); }

    float GetFieldOfView() const { return m_fov; }
    void  SetFieldOfView(float v) { m_fov = v; NotifyChanged("FieldOfView"); }

    // expected to be a PVInstance (BasePart etc) — stored as a plain
    // InstanceRef same as ObjectValue-style refs elsewhere (Workspace.
    // CurrentCamera does da same), CameraController does da
    // dynamic_pointer_cast<PVInstance> when it actually reads dis
    InstanceRef GetCameraSubject() const { return m_cameraSubject; }
    void        SetCameraSubject(InstanceRef v) { m_cameraSubject = v; NotifyChanged("CameraSubject"); }

    // plain int, not da C++ enum class directly — PropTraits only
    // knows primitives, same reasoning as BaseScript::RunContextType.
    // see Enum.CameraType registered in LuaVM.cpp for da Lua-side values
    int  GetCameraType() const { return m_cameraType; }
    void SetCameraType(int v) { m_cameraType = v; NotifyChanged("CameraType"); }

    // --- PVInstance ---
    CFrame GetPivot() const override { return m_cframe; }
    void   PivotTo(const CFrame& v) override { SetCFrame(v); }

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "Camera") return true;
        return PVInstance::IsA(ClassName);
    }

private:
    // just (0, 20, 20), identity rotation — looks flat along world -Z,
    // NOT aimed down at da origin (real Roblox's old default also had a
    // 45° tilt baked into da rotation, didnt bother matching dat part,
    // just set CFrame yourself if you actually want it aimed somewhere)
    CFrame      m_cframe        = CFrame(Vector3(0, 20, 20));
    float       m_fov           = 70.f; // matches real Roblox default
    InstanceRef m_cameraSubject;
    int         m_cameraType    = static_cast<int>(CameraTypeEnum::FreeCam);
};

SLATE_CLASS_BEGIN(Camera, PVInstance)
    SLATE_PROP(Camera, "CFrame",         GetCFrame,         SetCFrame)
    SLATE_PROP(Camera, "FieldOfView",    GetFieldOfView,    SetFieldOfView)
    SLATE_PROP(Camera, "CameraSubject",  GetCameraSubject,  SetCameraSubject)
    SLATE_PROP(Camera, "CameraType",     GetCameraType,     SetCameraType)
SLATE_CLASS_END(Camera, PVInstance, Instance)

SLATE_ENUM("CameraType", Camera::CameraTypeEnum)