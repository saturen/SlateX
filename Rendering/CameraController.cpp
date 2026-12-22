/*
    SlateX - 2026
*/
#include "CameraController.hpp"
#include "../Engine/FemkaDM/DataModel.hpp"
#include "../Engine/FemkaDM/Workspace.hpp"
#include "../Engine/FemkaDM/Camera.hpp"
#include "../Engine/FemkaDM/PVInstance.hpp"
#include "../Engine/Input/InputService.hpp"
#include <algorithm>
#include <cmath>

namespace {
    // raw SDL_SCANCODE_* values — see InputService.cpp's Enum.KeyCode
    // table for da exact same numbers, kept in sync by hand since dis
    // is C++ reading raw input directly, not going through Lua's Enum
    constexpr int kScanW       = 26;
    constexpr int kScanA       = 4;
    constexpr int kScanS       = 22;
    constexpr int kScanD       = 7;
    constexpr int kScanQ       = 20;
    constexpr int kScanE       = 8;
    constexpr int kScanLCtrl   = 224;
    constexpr int kScanLShift  = 225;

    constexpr float kMouseSensitivity = 0.0035f; // radians per pixel of mouse delta
    constexpr float kPitchClamp       = 1.5533f; // ~89 degrees, just shy of straight up/down (avoids gimbal flip at exactly 90)
    constexpr float kPi               = 3.14159265f;
}

CameraController& CameraController::Get() {
    static CameraController Instance;
    return Instance;
}

void CameraController::Update(float Dt) {
    auto Ws = DataModel::GetWorkspace();
    if (!Ws) return;
    auto Cam = Ws->GetCamera();
    if (!Cam) return;

    switch (static_cast<Camera::CameraTypeEnum>(Cam->GetCameraType())) {
        case Camera::CameraTypeEnum::FreeCam: UpdateFreeCam(*Cam, Dt); break;
        case Camera::CameraTypeEnum::Custom:  UpdateCustom(*Cam);      break;
        case Camera::CameraTypeEnum::Fixed:   UpdateFixed(*Cam);       break;
    }
}

void CameraController::UpdateFreeCam(Camera& Cam, float Dt) {
    auto& Input = InputService::Get();
    bool RmbDown = Input.IsMouseButtonDown(2);

    // capture only on da actual press/release EDGE, not every frame —
    // SDLWindow only calls SDL_SetRelativeMouseMode when da requested
    // state CHANGES anyway, so dis isnt strictly required for
    // correctness, but it keeps da intent obvious right here too
    if (RmbDown != m_rmbWasDown) Input.SetMouseCapture(RmbDown);
    m_rmbWasDown = RmbDown;

    if (RmbDown) {
        m_freeYaw   -= Input.GetMouseDeltaX() * kMouseSensitivity;
        m_freePitch -= Input.GetMouseDeltaY() * kMouseSensitivity;
        m_freePitch  = std::clamp(m_freePitch, -kPitchClamp, kPitchClamp);
    }

    // scroll changes FLY SPEED here, not zoom — dis camera has no
    // notion of "distance from anything" to zoom toward, it just flies
    int Scroll = Input.GetScrollDelta();
    if (Scroll != 0) {
        m_freeSpeed *= std::pow(1.15f, static_cast<float>(Scroll));
        m_freeSpeed  = std::clamp(m_freeSpeed, 0.5f, 1000.f);
    }

    CFrame Rotation = CFrame::FromYawPitch(m_freeYaw, m_freePitch, Vector3());
    Vector3 Forward = Rotation.LookVector();
    Vector3 Right   = Rotation.RightVector();

    // WASD always works without RMB, but vertical (Q/E) is RMB-only —
    // Q down, E up (Studio-style); Shift/Ctrl below act as speed modifiers
    Vector3 Move;
    if (Input.IsKeyDown(kScanW)) Move = Move + Forward;
    if (Input.IsKeyDown(kScanS)) Move = Move - Forward;
    if (Input.IsKeyDown(kScanD)) Move = Move + Right;
    if (Input.IsKeyDown(kScanA)) Move = Move - Right;
    if (RmbDown) {
        if (Input.IsKeyDown(kScanE)) Move = Move + Vector3(0, 1, 0);
        if (Input.IsKeyDown(kScanQ)) Move = Move - Vector3(0, 1, 0);
    }

    Vector3 NewPos = Cam.GetCFrame().Position;
    // modifiers scale the cruise speed: Shift = crawl, Ctrl = sprint.
    // Alt stays reserved for later
    float Speed = m_freeSpeed;
    if (Input.IsKeyDown(kScanLShift))      Speed *= 0.3f;
    else if (Input.IsKeyDown(kScanLCtrl))  Speed *= 3.f;
    if (Move.Magnitude() > 1e-6f)
        NewPos = NewPos + Move.Normalized() * (Speed * Dt);

    Rotation.Position = NewPos;
    Cam.SetCFrame(Rotation);
}

void CameraController::UpdateCustom(Camera& Cam) {
    auto Subject = std::dynamic_pointer_cast<PVInstance>(Cam.GetCameraSubject());
    if (!Subject) return; // nothing to orbit — leave da camera parked wherever it currently is

    auto& Input = InputService::Get();
    bool RmbDown = Input.IsMouseButtonDown(2);

    // SAME capture mechanism as FreeCam (hide + relative deltas) for
    // now — real visual distinction da brief asked for ("cursor
    // freezes in place, not warped to center") would need InputService
    // to support hiding da cursor WITHOUT also recentering it every
    // frame, which it doesnt yet (SetMouseCapture couples bof
    // concepts together, see InputService.hpp). Functionally
    // identical drag-to-orbit either way, just flagging dis isnt
    // pixel-perfect to what was described
    if (RmbDown != m_rmbWasDown) Input.SetMouseCapture(RmbDown);
    m_rmbWasDown = RmbDown;

    if (RmbDown) {
        m_orbitYaw   -= Input.GetMouseDeltaX() * kMouseSensitivity;
        m_orbitPitch -= Input.GetMouseDeltaY() * kMouseSensitivity;
        m_orbitPitch  = std::clamp(m_orbitPitch, -kPitchClamp, kPitchClamp);
    }

    int Scroll = Input.GetScrollDelta();
    if (Scroll != 0) {
        m_orbitDistance -= static_cast<float>(Scroll) * 1.5f;
        m_orbitDistance  = std::clamp(m_orbitDistance, 1.f, 500.f);
    }

    Vector3 SubjectPos = Subject->GetPivot().Position;

    // camera sits BEHIND da orbit angle looking AT da subject — same
    // rotation used for bof where da camera POINTS and where it
    // physically SITS (its local -Z, scaled out by m_orbitDistance,
    // away from da subject)
    CFrame Rotation = CFrame::FromYawPitch(m_orbitYaw, m_orbitPitch, Vector3());
    Vector3 CamPos = SubjectPos - Rotation.LookVector() * m_orbitDistance;

    Rotation.Position = CamPos;
    Cam.SetCFrame(Rotation);
}

void CameraController::UpdateFixed(Camera& Cam) {
    auto Subject = std::dynamic_pointer_cast<PVInstance>(Cam.GetCameraSubject());
    if (!Subject) return; // nothing to nail to — leave da camera parked wherever it currently is

    // no user input at all for dis type — fixed 5-stud offset behind
    // da subject along ITS OWN LookVector ("watching its back"), and
    // matches da subject's rotation outright (same R, just a different
    // Position) rather dan computing a fresh look-at — dat's what
    // "nailed to da part" means here, da camera turns exactly when da
    // part turns, no smoothing/lag, no separate orientation of its own
    CFrame SubjectCf = Subject->GetPivot();
    CFrame CamCf = SubjectCf;
    CamCf.Position = SubjectCf.Position - SubjectCf.LookVector() * 5.f;
    Cam.SetCFrame(CamCf);
}