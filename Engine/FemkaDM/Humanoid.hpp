/*
    SlateX - 2026
*/
#pragma once
#include "Instance.hpp"
#include "RenderableRegistry.hpp"
#include "../Math/Vector3.hpp"
#include "../../Network/Shared/Signal.hpp"
#include "WeldConstraint.hpp"
#include <cmath>
#include <algorithm>

// Humanoid — centralizes character movement/jump logic dat used to be
// hand-rolled directly in Join.php's WASD loop. A script (or future
// AI-controlled NPC) calls :Move(direction) + sets .Jump = true; da
// ACTUAL physics application (Velocity/rotation writes onto RootPart,
// same AngularFactor-locked-rotation trick as before) happens in
// PhysicsService::StepOnce, once per fixed physics tick, for every
// Humanoid dis process owns (ownership determined via RootPart's
// NetworkOwner, same IsMine logic as BaseParts).
//
// deliberately has NO idea Camera exists — Camera is client-only (see
// Workspace.hpp), while Humanoid/PhysicsService run SYMMETRICALLY on
// server AND client for owned bodies. Move()'s Direction argument is
// always expected to be already-world-space; any camera-relative
// resolution (turning raw WASD input into "da direction da camera is
// currently facing") has to happen in Lua, client-side, BEFORE calling
// :Move() — see Join.php. Keeping dat split here is what lets
// Humanoid work identically regardless of which process is driving it.
class Humanoid : public Instance {
public:
    Humanoid() : Instance("Humanoid") {}

    // who's in charge of da body. only Moving runs da force motor right
    // now (see PhysicsService::DriveHumanoid), da rest are scaffolds:
    //   Kinematic - motor off, body left to physics/scripts (Roblox's Physics state)
    //   Knocked   - ragdolled, motor off
    //   GettingUp - recovering from Knocked
    //   Climbing  - ladder/truss, gets its own motor later
    // plain int values on da Lua side, see Enum.HumanoidStateType
    enum class StateType : int {
        Moving    = 0,
        Kinematic = 1,
        Knocked   = 2,
        GettingUp = 3,
        Climbing  = 4,
    };

    // fires ONCE, da moment Health first reaches 0 — same "one-shot,
    // never fires again for dis Humanoid" contract as real Roblox
    // (dying doesn't un-fire if someone sets Health back up afterward,
    // see SetHealth's guard below; a genuine respawn means a whole NEW
    // Humanoid instance, not resurrecting dis one). No args, matches
    // real Roblox's Died(). Native sol2 member — see GuiButton's own
    // Signal fields for da same "cant use da SLATE_CLASS_END macro for
    // dis, gotta hand-bind it" reasoning, applies here too since
    // Humanoid already has a hand-written RegisterBindLua anyway (Move)
    Signal Died;

    // current/max HP — plain float health pool, same semantics as real
    // Roblox's Humanoid.Health/.MaxHealth. Health is clamped to
    // [0, MaxHealth] on every write (bof direct SetHealth AND
    // TakeDamage go through da same clamp+death-check path below)
    float GetHealth() const { return m_health; }
    void  SetHealth(float v) {
        v = std::clamp(v, 0.f, m_maxHealth);
        if (m_health == v) return;
        m_health = v;
        NotifyChanged("Health");
        CheckDeath();
    }

    float GetMaxHealth() const { return m_maxHealth; }
    void  SetMaxHealth(float v) {
        m_maxHealth = v;
        NotifyChanged("MaxHealth");
        // re-clamp current Health in case MaxHealth just shrank below it
        SetHealth(m_health);
    }

    // matches real Roblox's Humanoid:TakeDamage(amount) — negative
    // amounts genuinely heal (also matches real Roblox behavior),
    // da actual clamping/Died-firing all lives in SetHealth so dis
    // stays a one-liner
    void TakeDamage(float Amount) { SetHealth(m_health - Amount); }

    // read-only — true da instant Died fires, stays true forever after
    // (see Died's own doc comment on why dis Humanoid never comes back)
    bool GetIsDead() const { return m_dead; }

    // matches real Roblox's Humanoid.BreakJointsOnDeath (default true
    // dere too) — widout dis, a dead rig would just keep hanging
    // togeder as one lifeless kinematic-follower compound forever,
    // frozen in whatever pose it died in. Wif it, CheckDeath calls
    // BreakJoints() BEFORE firing Died, so any Died handler already
    // sees a properly ragdolled/fallen-apart rig
    bool GetBreakJointsOnDeath() const { return m_breakJointsOnDeath; }
    void SetBreakJointsOnDeath(bool v) { m_breakJointsOnDeath = v; NotifyChanged("BreakJointsOnDeath"); }

    // matches real Roblox's Humanoid:BreakJoints() — nukes every
    // WeldConstraint under dis rig (walks up to da Model dis Humanoid
    // is parented to, den scans ITS descendants). PhysicsWorld picks
    // dis up entirely on its own next tick: SyncWeldedAssemblies
    // rebuilds da cluster once a weld disappears from TrackedWelds,
    // sees da compound shrink down to singleton roots, and gives EACH
    // part its own real rigidBody instead of following RootPart
    // kinematically — dat's da whole "rig actually falls apart" effect,
    // no bespoke ragdoll code needed on dis side at all
    void BreakJoints() {
        auto Rig = GetParent();
        if (!Rig) return;
        for (auto& Desc : Rig->GetDescendants()) {
            if (auto Weld = std::dynamic_pointer_cast<WeldConstraint>(Desc))
                Weld->Destroy();
        }
    }

    // distance RootPart floats ABOVE its actual ground-contact point —
    // matches real Roblox's actual HipHeight semantics: da character's
    // real collision/ground-detection happens HipHeight studs BELOW
    // wherever RootPart itself gets displayed. Applied in
    // PhysicsWorld::SyncCharacter/GetCharacterCFrame — da underlying
    // btKinematicCharacterController's ghost object sits at da true
    // (lower) contact point, and every consumer of RootPart's CFrame
    // (rendering, welded Torso/limbs) sees da offset-adjusted, higher
    // position instead. Takes effect immediately if changed at runtime
    float GetHipHeight() const { return m_hipHeight; }
    void  SetHipHeight(float v) { m_hipHeight = v; NotifyChanged("HipHeight"); }

    float GetWalkSpeed() const { return m_walkSpeed; }
    void  SetWalkSpeed(float v) { m_walkSpeed = v; NotifyChanged("WalkSpeed"); }

    // initial upward velocity on jump, studs/sec — matches real
    // Roblox's legacy JumpPower naming. Default (50) matches real
    // Roblox's OWN classic default specifically because of da jump-
    // height math: btKinematicCharacterController integrates
    // verticalVelocity -= gravity*dt every step, giving a peak jump
    // height of JumpPower²/(2*Gravity). At our (Roblox-matching)
    // gravity of 196.2 studs/sec², JumpPower=24 (an earlier, un-tuned
    // default) only gave ~1.47 studs of height — barely half da
    // Torso's own height. 50 gives ~6.4 studs, a normal-feeling jump
    float GetJumpPower() const { return m_jumpPower; }
    void  SetJumpPower(float v) { m_jumpPower = v; NotifyChanged("JumpPower"); }

    // max radians/sec da rig's facing can actually turn — WITHOUT dis,
    // a sudden big direction reversal (W then immediately S) snaps
    // RootPart's rotation instantly, and since limbs sit at NON-ZERO
    // offsets from Torso's center (arms/legs, unlike Head which sits
    // ON da yaw axis itself), deir REQUIRED position (per da frozen
    // weld offset) suddenly needs to swap sides in one physics step —
    // da constraint solver tries to close dat huge gap instantly and
    // da whole rig visibly explodes/flails. Limiting turn RATE instead
    // of snapping gives da solver a small, resolvable delta every
    // tick instead. Default (~4*pi rad/sec) does a full 180° reversal
    // in about a quarter second — snappy but not violent
    float GetTurnSpeed() const { return m_turnSpeed; }
    void  SetTurnSpeed(float v) { m_turnSpeed = v; NotifyChanged("TurnSpeed"); }

    // da actual physics-simulated body dis Humanoid drives — SERVER-
    // ONLY writable (see PropertyDescriptor::serverOnly), same
    // reasoning as Player.Character: a client repointing its own
    // Humanoid.RootPart at some OTHER body would let it drive physics
    // it has no business touching
    InstanceRef GetRootPart() const { return m_rootPart; }
    void        SetRootPart(InstanceRef v) { m_rootPart = v; NotifyChanged("RootPart"); }

    // client REQUESTS a jump by setting dis true — NOT server-only,
    // same "client requests, physics honors if eligible" pattern real
    // Roblox itself uses for da same property.
    //
    // HumanoidController now mirrors dis continuously (every frame,
    // Jump = "is Space currently held"), NOT edge-triggered — used to
    // only set true on da press frame, widout ever clearing it itself,
    // relying entirely on PhysicsService::DriveHumanoid resetting it
    // back to false once consumed. Dat had a real bug: press Space
    // WHILE airborne, and it just stayed true, STALE, until landing,
    // den fired an unwanted jump even doh da player released Space
    // ages ago. Continuous mirroring fixes dis (Jump is false by da
    // time you land if Space isnt still held) AND gives "hold Space to
    // keep jumping on ground" for free, widout DriveHumanoid needing
    // to reset it at all anymore — see its own updated comment.
    //
    // Dirty-checked (skips NotifyChanged if da value didnt actually
    // change) specifically BECAUSE it's set every single frame now —
    // widout dis, holding (or not holding) Space for N frames would
    // broadcast N identical "Jump changed" network packets for
    // absolutely no reason
    bool GetJump() const { return m_jump; }
    void SetJump(bool v) {
        if (m_jump == v) return;
        m_jump = v;
        NotifyChanged("Jump");

        // rising edge only (false->true) — dis is da actual "player
        // just pressed Space" moment, even doh da caller above sends
        // dis continuously every frame. Buffer it for kJumpBufferWindow
        // seconds so a press slightly BEFORE touching ground still
        // fires da hop da instant we land, instead of needing da
        // frame-perfect timing vanilla Roblox demands. See
        // PhysicsService::DriveHumanoid for where dis actually gets
        // consumed
        if (v) m_jumpBufferTimeRemaining = kJumpBufferWindow;
    }

    // --- jump forgiveness bookkeeping, PhysicsService-internal only ---
    // NOT reflected/replicated properties, NOT exposed to Lua — purely
    // local timing state, recomputed independently on server AND on
    // whichever client owns dis Humanoid, same as da rest of da
    // character-controller math already is

    static constexpr float kJumpBufferWindow = 0.15f; // seconds a Space-press stays "queued" waiting to land
    static constexpr float kCoyoteWindow      = 0.15f; // seconds after leaving ground a jump still counts as grounded

    // called once per fixed physics tick, BEFORE checking whether to
    // actually jump dis tick — refreshes coyote time whenever actually
    // grounded, counts bof timers down odderwise
    void TickJumpForgiveness(float Dt, bool Grounded) {
        if (Grounded) m_coyoteTimeRemaining = kCoyoteWindow;
        else if (m_coyoteTimeRemaining > 0.f) m_coyoteTimeRemaining -= Dt;

        if (m_jumpBufferTimeRemaining > 0.f) m_jumpBufferTimeRemaining -= Dt;
    }

    // true if EIDER actually grounded dis tick (da normal vanilla-
    // Roblox case) OR we left ground within da last kCoyoteWindow
    // seconds widout jumping since
    bool CanJumpWithCoyote(bool Grounded) const { return Grounded || m_coyoteTimeRemaining > 0.f; }
    bool HasBufferedJump() const { return m_jumpBufferTimeRemaining > 0.f; }

    // both consumed immediately da moment a jump actually fires —
    // buffer bc it's one-shot per press, coyote bc widout dis, holding
    // Space would keep re-triggering da SAME hop every tick for da
    // whole 150ms after leaving ground (an accidental infinite-jump
    // exploit), not just da one grace-period use it's meant for
    void ConsumeJumpBuffer() { m_jumpBufferTimeRemaining = 0.f; }
    void ConsumeCoyote()     { m_coyoteTimeRemaining     = 0.f; }

    // read-only — current normalized movement direction, world-space,
    // whatever da last :Move() call set it to (zero vector if not
    // currently trying to move)
    Vector3 GetMoveDirection() const { return m_moveDirection; }

    // requests movement in Direction (world-space, gets normalized
    // internally — magnitude doesnt matter, only da direction does).
    // A zero/near-zero Direction means "stop moving" — facing (see
    // GetLastYaw) deliberately ISNT reset when dat happens, matches
    // how a normal character controller behaves (you keep facing
    // whichever way you last walked, you dont snap back to some
    // default just because you stopped)
    void Move(Vector3 Direction) {
        float Mag = Direction.Magnitude();
        if (Mag > 1e-4f) {
            m_moveDirection = Direction / Mag;
            // yaw derivation matches CFrame::FromYawPitch's own
            // convention (LookVector at yaw=0 is (0,0,-1)) — solving
            // LookVector(Yaw) == (Dir.X, 0, Dir.Z) gives dis formula,
            // same one Join.php used to compute by hand before Move()
            // centralized it here. Dis is da TARGET — da actual
            // applied rotation catches up to it gradually, see
            // StepTurn/GetCurrentYaw, not snapped here directly
            m_targetYaw = std::atan2(-m_moveDirection.X, -m_moveDirection.Z);
        } else {
            m_moveDirection = Vector3(0, 0, 0);
        }
    }

    // called by PhysicsService::DriveHumanoid once per fixed physics
    // tick — advances m_currentYaw toward m_targetYaw by at most
    // TurnSpeed*FixedDt radians, via da SHORTEST path around da circle
    // (wrapping da delta into [-pi, pi] first — widout dis, turning
    // from say 179° to -179° would da LONG way around instead of da
    // obvious 2° step). Dis IS da actual mechanism dat fixes da
    // "reversing direction explodes da rig" problem — see TurnSpeed's
    // own doc comment for da full story
    void StepTurn(float FixedDt) {
        float Delta = m_targetYaw - m_currentYaw;
        constexpr float kPi = 3.14159265f;
        while (Delta > kPi)  Delta -= 2.f * kPi;
        while (Delta < -kPi) Delta += 2.f * kPi;

        float MaxStep = m_turnSpeed * FixedDt;
        if (Delta > MaxStep)       Delta = MaxStep;
        else if (Delta < -MaxStep) Delta = -MaxStep;

        m_currentYaw += Delta;
    }

    // C++-only, not Lua-exposed — PhysicsService reads dis directly
    // every physics tick to keep RootPart facing da right way even
    // while standing still. Dis is da SMOOTHED/CURRENT yaw (see
    // StepTurn), NOT da raw target — dat distinction is da whole point
    float GetCurrentYaw() const { return m_currentYaw; }

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "Humanoid") return true;
        return Instance::IsA(ClassName);
    }

    // --- force-based character controller state ---
    // set by ApplyCharacterForces' floor raycast each tick, read by
    // TickJumpForgiveness for coyote time
    bool GetGrounded() const { return m_grounded; }
    void SetGrounded(bool v) { m_grounded = v; }

    // jump force state — force-based jump persists across ticks until
    // target velocity reached, timer expires, or ceiling hit
    bool IsJumping() const { return m_isJumping; }
    void StartJump(float MaxTime) { m_isJumping = true; m_jumpTimer = MaxTime; }
    void StopJump() { m_isJumping = false; m_jumpTimer = 0.f; }
    void TickJumpTimer(float Dt) { if (m_jumpTimer > 0.f) m_jumpTimer -= Dt; }
    bool JumpTimerExpired() const { return m_jumpTimer <= 0.f; }

    bool GetBunnihop() const { return m_bunnihop; }
    void SetBunnihop(bool v) { m_bunnihop = v; NotifyChanged("Bunnihop"); }

    // --- state machine ---
    // placeholder durations, same 1.5s as da old stun idea
    static constexpr float kKnockedTime = 1.5f;
    static constexpr float kGetUpTime   = 0.6f;

    int       GetState()     const { return static_cast<int>(m_state); }
    StateType GetStateType() const { return m_state; }
    float     GetStateTime() const { return m_stateTime; }

    // da motor only runs in Moving for now
    bool StateRunsMotor() const { return m_state == StateType::Moving; }

    // only queues it, EvaluateStateMachine applies it next tick so
    // transitions always land on a tick boundary
    void RequestState(StateType S) { m_pendingState = S; m_hasPendingState = true; }

    // once per fixed tick on da owning side, BEFORE da motor. dis is da
    // ONE place state changes happen -- knock triggers (impacts, big
    // hits) plug into da Moving case when we get to dem
    void EvaluateStateMachine(float Dt) {
        m_stateTime += Dt;

        // dead stays knocked forever, not even a request pulls it back
        if (m_dead) {
            m_hasPendingState = false;
            if (m_state != StateType::Knocked) EnterState(StateType::Knocked);
            return;
        }

        if (m_hasPendingState) {
            m_hasPendingState = false;
            if (m_pendingState != m_state) EnterState(m_pendingState);
        }

        switch (m_state) {
            case StateType::Moving:    break;
            case StateType::Kinematic: break; // stays till a script changes it
            case StateType::Knocked:
                if (m_stateTime >= kKnockedTime) EnterState(StateType::GettingUp);
                break;
            case StateType::GettingUp:
                if (m_stateTime >= kGetUpTime) EnterState(StateType::Moving);
                break;
            case StateType::Climbing:  break; // ladder code requests da exit
        }
    }

public:
    ~Humanoid() override {
        if (m_regIndex != RenderableRegistry::kInvalid)
            RenderableRegistry::Get().Remove(RenderableType::Humanoid, this, m_regIndex);
    }

protected:
    void OnWorkspaceEnter() override { RenderableRegistry::Get().Add(RenderableType::Humanoid, this, m_regIndex); }
    void OnWorkspaceLeave() override { RenderableRegistry::Get().Remove(RenderableType::Humanoid, this, m_regIndex); }
    uint32_t m_regIndex = RenderableRegistry::kInvalid;

private:
    // fires Died exactly once, da instant Health first hits 0 — pulled
    // out of SetHealth itself just so TakeDamage's doc comment doesn't
    // have to re-explain da one-shot guard inline
    void CheckDeath() {
        if (m_dead || m_health > 0.f) return;
        m_dead = true;
        if (m_breakJointsOnDeath) BreakJoints();
        Died.Fire({});
    }

    void EnterState(StateType New) {
        StateType Old = m_state;
        m_state = New;
        m_stateTime = 0.f;

        // leaving da motor: drop a half-done jump and queued presses so
        // nothing stale fires when we come back
        if (Old == StateType::Moving) {
            StopJump();
            m_jumpBufferTimeRemaining = 0.f;
            m_coyoteTimeRemaining     = 0.f;
        }

        NotifyChanged("State");
        // per-state enter hooks (ragdoll on/off, getup anim) go here
    }

    float       m_health = 100.f;
    float       m_maxHealth = 100.f;
    bool        m_dead = false;
    bool        m_breakJointsOnDeath = true; // matches real Roblox's own default
    float       m_hipHeight = 0.f; // R6-style default (no hover) — see GetHipHeight's doc comment
    float       m_walkSpeed = 16.f;
    float       m_jumpPower = 50.f; // see GetJumpPower's doc comment for da math on why 24 was too low
    float       m_turnSpeed = 12.566f; // ~4*pi rad/sec, see TurnSpeed's doc comment
    InstanceRef m_rootPart;
    bool        m_jump = false;
    bool        m_bunnihop = false;
    StateType   m_state = StateType::Moving;
    StateType   m_pendingState = StateType::Moving;
    bool        m_hasPendingState = false;
    float       m_stateTime = 0.f; // seconds in da current state
    float       m_jumpBufferTimeRemaining = 0.f; // see kJumpBufferWindow's doc comment
    float       m_coyoteTimeRemaining     = 0.f; // see kCoyoteWindow's doc comment
    Vector3     m_moveDirection;
    float       m_targetYaw  = 0.f; // where Move() wants us facing
    float       m_currentYaw = 0.f; // where we're ACTUALLY facing right now, catches up via StepTurn
    bool  m_grounded  = false;
    bool  m_isJumping = false;
    float m_jumpTimer = 0.f;
};

// EXPLICIT registration, not an anonymous-namespace static initializer —
// Humanoid.cpp has NO out-of-line member functions at all (everyting on
// dis class is inline right here in da header), meaning nothing ANYWHERE
// forces da linker to actually pull Humanoid.cpp's .o into da final
// binary in da first place — same exact "silently dropped from da
// static lib, registrator never runs" issue we hit wif Players.cpp
// early on (dat one had nothing but inline members eider). RATHER dan
// hoping some INCIDENTAL cross-TU call happens to force linkage (fragile,
// easy to accidentally break later by refactoring away da one call dat
// happened to save it) — dis gets called EXPLICITLY from LuaVM::Init(),
// guaranteed, no magic
void RegisterHumanoidClass();