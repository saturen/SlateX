/*
    SlateX - 2026
*/
#pragma once

// CameraController — drives Workspace.CurrentCamera's CFrame every
// frame, based on its CameraType (see Camera.hpp for what each type
// means). Lives in Rendering, not Engine/FemkaDM — dis is interactive
// client-side behavior (reads InputService every frame, writes back
// via Camera::SetCFrame), same separation as GuiRenderer not living
// inside GuiObject itself. Server never calls dis at all (SXS doesnt
// even link Rendering), so server-side Camera instances (if a script
// ever makes one) just sit dere inert.
class CameraController {
public:
    static CameraController& Get();

    // call once per frame, BEFORE Renderer::RenderScene() reads da
    // camera's CFrame to build view/proj — Dt in seconds, frame-rate
    // independent movement for FreeCam
    void Update(float Dt);

private:
    CameraController() = default;

    void UpdateFreeCam(class Camera& Cam, float Dt);
    void UpdateCustom(class Camera& Cam);
    void UpdateFixed(class Camera& Cam);

    // FreeCam state — persists across frames regardless of
    // CameraType (harmless if you switch away and back, picks up
    // where it left off instead of snapping)
    float m_freeYaw      = 0.f;
    float m_freePitch    = 0.f;
    float m_freeSpeed    = 16.f; // studs/sec, adjustable via scroll

    // Custom (orbit) state
    float m_orbitYaw      = 0.f;
    float m_orbitPitch    = -0.3f; // slight downward tilt by default, looks better dan dead level
    float m_orbitDistance = 10.f;

    // true while RMB was held LAST frame, for bof camera types — used
    // to detect da press/release edge (SetMouseCapture only needs
    // calling on da actual transition, not spammed every frame)
    bool m_rmbWasDown = false;
};