/*
    SlateX - 2026
*/
#pragma once
#include "Instance.hpp"
#include "Camera.hpp"
#include "../Reflection/Reflection.hpp"
#include "../Reflection/PropTraits.hpp"

// Workspace — game.Workspace, container for everything visible in da
// world (BasePart-s, eventually Model/Camera). Used to just be a bare
// Instance, like Lighting/ServerStorage — now it's its own class, so
// PartRenderer (and anything else dat specifically wants da world, not
// da services) can find it by TYPE via DataModel::GetWorkspace(),
// instead of reaching for da name "Workspace" by hand and risking
// confusing it with da rest of da game tree.
//
// Does NOT auto-create a default Camera anymore — dat used to live
// here via an AncestryChanged hook gated on BaseScript::IsProcessServer(),
// but dis class gets constructed identically on bof server AND client
// (same Workspace C++ class either way), and da server's own
// IsProcessServer() flag isnt actually TRUE yet at da exact moment its
// own Workspace gets built (LuaVM::Init() creates da DataModel/
// Workspace BEFORE da host script ever calls HostServer(), which is
// da thing dat actually flips da flag) — so da gate raced and lost,
// server ended up creating its own Camera too, which den replicated
// down as a SEPOND Camera alongside da client's own locally-created
// one. Simplest real fix: dont put client-only setup in a class dats
// shared between bof processes at all — see Client/Main.cpp, which
// only ever runs as da client, no gate/race possible dere
class Workspace : public Instance {
public:
    Workspace() : Instance("Workspace") { m_isWorkspaceRoot = true; m_inWorkspace = true; }

    // raw Reflection-property pair — gotta be exactly InstanceRef in/out
    // to match PropTraits<InstanceRef> (see MakeProperty<> in Reflection.hpp),
    // cant just take/return shared_ptr<Camera> directly here.
    //
    // NOREP — found out da hard way why dis matters: server's own
    // Workspace.CurrentCamera is genuinely null (server never creates a
    // Camera at all, see da comment up top), and SLATE_PROP defaults to
    // replicated=true. A regular SLATE_PROP here meant da SERVER'S null
    // got shipped down in every snapshot and OVERWROTE da client's own
    // locally-set Camera reference right after connecting — da Camera
    // INSTANCE itself stayed fine (still a child of Workspace, still
    // findable), but da CurrentCamera POINTER to it got nilled, so
    // CameraController::Update()'s `Ws->GetCamera()` started returning
    // null every frame and silently did nothing — no error, no crash,
    // just a camera dat never moved no matter what input came in.
    // CurrentCamera is side-local same as PlayerGui, never meant to
    // sync across da network at all
    InstanceRef GetCurrentCamera() const { return m_currentCamera; }
    void        SetCurrentCamera(InstanceRef v) { m_currentCamera = v; NotifyChanged("CurrentCamera"); }

    // typed convenience for C++ side (Renderer etc) — Lua just uses
    // .CurrentCamera directly through da property above
    std::shared_ptr<Camera> GetCamera() const {
        return std::dynamic_pointer_cast<Camera>(m_currentCamera);
    }

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "Workspace") return true;
        return Instance::IsA(ClassName);
    }

    // deathpit — same idea as real Roblox's Workspace.FallenPartsDestroyHeight.
    // PhysicsService::Tick checks every tracked part's Y each tick (server-side
    // only, see da comment dere for why) and nukes anyding dat falls below dis
    // and so... "alan. we are so fucked"
    float GetFallenPartsDestroyHeight() const { return m_fallenPartsDestroyHeight; }
    void  SetFallenPartsDestroyHeight(float v) { m_fallenPartsDestroyHeight = v; NotifyChanged("FallenPartsDestroyHeight"); }

    bool GetFallHeightEnabled() const { return m_fallHeightEnabled; }
    void SetFallHeightEnabled(bool v) { m_fallHeightEnabled = v; NotifyChanged("FallHeightEnabled"); }

private:
    InstanceRef m_currentCamera;
    float m_fallenPartsDestroyHeight = -500.f; // same default real Roblox uses
    bool  m_fallHeightEnabled = true;
};

SLATE_CLASS_BEGIN(Workspace, Instance)
    SLATE_PROP_NOREP(Workspace, "CurrentCamera", GetCurrentCamera, SetCurrentCamera)
    SLATE_PROP(Workspace, "FallenPartsDestroyHeight", GetFallenPartsDestroyHeight, SetFallenPartsDestroyHeight)
    SLATE_PROP(Workspace, "FallHeightEnabled",         GetFallHeightEnabled,        SetFallHeightEnabled)
SLATE_NON_CREATABLE(Workspace, Instance)