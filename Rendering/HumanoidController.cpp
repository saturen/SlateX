/*
    SlateX - 2026
*/
#include "HumanoidController.hpp"
#include "../Engine/FemkaDM/DataModel.hpp"
#include "../Engine/FemkaDM/Workspace.hpp"
#include "../Engine/FemkaDM/Camera.hpp"
#include "../Engine/FemkaDM/Player.hpp"
#include "../Engine/FemkaDM/Humanoid.hpp"
#include "../Engine/Input/InputService.hpp"

namespace {
    // same raw SDL_SCANCODE_* values as CameraController.cpp uses —
    // kept in sync by hand since dis is C++ reading raw input
    // directly, not going through Lua's Enum.KeyCode table
    constexpr int kScanW     = 26;
    constexpr int kScanA     = 4;
    constexpr int kScanS     = 22;
    constexpr int kScanD     = 7;
    constexpr int kScanSpace = 44;
}

HumanoidController& HumanoidController::Get() {
    static HumanoidController Instance;
    return Instance;
}

void HumanoidController::Update() {
    auto LocalPlayer = Player::GetLocalPlayer();
    if (!LocalPlayer) return; // not connected, or LocalPlayer hasnt been assigned yet

    auto Character = LocalPlayer->GetCharacter();
    if (!Character) return; // server hasnt assigned Player.Character yet — nothing to drive

    auto Hum = std::dynamic_pointer_cast<Humanoid>(Character->FindFirstChildOfClass("Humanoid"));
    if (!Hum) return; // Character exists but has no Humanoid child (not a rig built our way, or still mid-replication)

    auto& Input = InputService::Get();
    Vector3 Dir;

    // camera-relative — W always walks toward wherever da camera is
    // CURRENTLY facing, not a fixed world axis. Same math dat used to
    // live in Join.php's spawn() loop, just moved here now dat dis is
    // an engine-level system instead of someting a script hand-rolls.
    // Flatten bof vectors onto da horizontal plane first (zero out Y)
    // so looking up/down doesnt tilt da walk direction, only
    // left/right orbiting does
    auto Ws  = DataModel::GetWorkspace();
    auto Cam = Ws ? Ws->GetCamera() : nullptr;
    if (Cam) {
        CFrame CamCf = Cam->GetCFrame();
        Vector3 Forward = CamCf.LookVector();
        Vector3 Right   = CamCf.RightVector();
        Vector3 FlatForward(Forward.X, 0.f, Forward.Z);
        Vector3 FlatRight(Right.X, 0.f, Right.Z);
        if (FlatForward.Magnitude() > 1e-3f) FlatForward = FlatForward.Normalized();
        if (FlatRight.Magnitude()   > 1e-3f) FlatRight   = FlatRight.Normalized();

        if (Input.IsKeyDown(kScanW)) Dir = Dir + FlatForward;
        if (Input.IsKeyDown(kScanS)) Dir = Dir - FlatForward;
        if (Input.IsKeyDown(kScanA)) Dir = Dir - FlatRight;
        if (Input.IsKeyDown(kScanD)) Dir = Dir + FlatRight;
    }
    // no Camera at all (FreeCam-only setup, or Camera type doesnt
    // matter here — dis just needs SOME CFrame to be camera-relative
    // against) — Dir just stays zero, Humanoid::Move(zero) below
    // correctly reads as "not moving", same as normal

    // Humanoid::Move handles normalization/zero-direction internally —
    // always safe to call every frame regardless of whether Dir ended
    // up zero or not, same as before when Join.php did dis by hand
    Hum->Move(Dir);

    // Jump — used to be edge-triggered (only set true on da press
    // FRAME, never explicitly cleared here, relying entirely on
    // PhysicsService::DriveHumanoid resetting it back to false once
    // consumed). Dat had a real bug: if Space got pressed WHILE
    // airborne (CanJump()==false), DriveHumanoid's own reset only ever
    // happens INSIDE da "actually jumped" branch — so da true value
    // just sat dere, STALE, until landing, den fired an unwanted jump
    // even doh da player had long since released Space (or never
    // meant to buffer it at all).
    //
    // Fix: SetJump continuously mirrors da CURRENT held-state of
    // Space, every frame, no edge-detection at all. DriveHumanoid
    // correspondingly no longer resets Jump back to false after
    // consuming it (see its own updated comment) — dis IS da "held"
    // signal now, not a one-shot request. Side effects, bof intended:
    // - release Space while airborne -> Jump is false by da time you
    //   land, no stale queued jump ever fires
    // - HOLD Space while grounded -> jumps da instant you touch
    //   ground, repeatedly, for as long as it's held (matches da
    //   request for continuous-hold-to-bunnyhop behavior)
    bool SpaceDown = Input.IsKeyDown(kScanSpace);
    Hum->SetJump(SpaceDown);
}