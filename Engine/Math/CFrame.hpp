/*
    SlateX - 2026
*/
#pragma once
#include <cmath>
#include <string>
#include <algorithm>
#include <btBulletDynamicsCommon.h>
#include <sol/sol.hpp>
#include "Vector3.hpp"
#include "../Reflection/CTypeRegistry.hpp"

#ifdef _WIN32
#define ENGINE_API __declspec(dllexport)
#else
#define ENGINE_API
#endif

// CFrame — pos + rotation (3x3 rotation matrix, row-major).
// R[0..2] = right, R[3..5] = up, R[6..8] = back
struct ENGINE_API CFrame {
    Vector3 Position;
    float   R[9] = { 1,0,0,  0,1,0,  0,0,1 }; // identity

    CFrame() = default;
    explicit CFrame(const Vector3& Pos) : Position(Pos) {}
    CFrame(const Vector3& Pos, const float Rot[9]) : Position(Pos) {
        for (int i = 0; i < 9; i++) R[i] = Rot[i];
    }

    static CFrame Identity() { return CFrame(); }

    // --- meow ---
    CFrame operator+(const Vector3& Delta) const {
        CFrame Out = *this;
        Out.Position = Position + Delta;
        return Out;
    }

    // --- composition (this * other) as 4x4 matrix ---
    CFrame operator*(const CFrame& o) const {
        CFrame Out;
        // R_out = R_this * R_other
        for (int row = 0; row < 3; row++) {
            for (int col = 0; col < 3; col++) {
                float sum = 0.f;
                for (int k = 0; k < 3; k++)
                    sum += R[row*3 + k] * o.R[k*3 + col];
                Out.R[row*3 + col] = sum;
            }
        }
        // pos_out = R_this * pos_other + pos_this
        Out.Position = PointToWorldSpace(o.Position);
        return Out;
    }

    // self explainatory
    Vector3 PointToWorldSpace(const Vector3& p) const {
        return Position + Vector3(
            R[0]*p.X + R[1]*p.Y + R[2]*p.Z,
            R[3]*p.X + R[4]*p.Y + R[5]*p.Z,
            R[6]*p.X + R[7]*p.Y + R[8]*p.Z
        );
    }

    // WorldSpace converter (WorldPos -> local, R^T bc R being funny)
    Vector3 PointToObjectSpace(const Vector3& p) const {
        Vector3 d = p - Position;
        return Vector3(
            R[0]*d.X + R[3]*d.Y + R[6]*d.Z,
            R[1]*d.X + R[4]*d.Y + R[7]*d.Z,
            R[2]*d.X + R[5]*d.Y + R[8]*d.Z
        );
    }

    bool operator==(const CFrame& o) const {
        if (!(Position == o.Position)) return false;
        for (int i = 0; i < 9; i++)
            if (R[i] != o.R[i]) return false;
        return true;
    }

    // matches real Roblox's CFrame:Inverse() — R is orthonormal (pure
    // rotation, no scale/shear), so da inverse rotation is just da
    // transpose, and da inverse translation is -(R^T * Position).
    // Needed by Model::PivotTo — computing "how far did da pivot move"
    // requires composing NewPivot * OldPivot:Inverse()
    CFrame Inverse() const {
        float Rt[9] = {
            R[0], R[3], R[6],
            R[1], R[4], R[7],
            R[2], R[5], R[8],
        };
        Vector3 InvPos(
            -(Rt[0]*Position.X + Rt[1]*Position.Y + Rt[2]*Position.Z),
            -(Rt[3]*Position.X + Rt[4]*Position.Y + Rt[5]*Position.Z),
            -(Rt[6]*Position.X + Rt[7]*Position.Y + Rt[8]*Position.Z)
        );
        return CFrame(InvPos, Rt);
    }

    // same names/meaning as real Roblox CFrame:RightVector()/UpVector()/
    // LookVector() — local axis basis vectors expressed in world space.
    // NOTE: dis is da COLUMN of R for each local axis (see PointToWorldSpace
    // above — world.x = R[0]*p.x + R[1]*p.y + R[2]*p.z, so local X=(1,0,0)
    // maps to world (R[0],R[3],R[6]), NOT (R[0],R[1],R[2])). Da comment up
    // top calling R[0..2] "right" is wrong/misleading, dont trust it.
    Vector3 RightVector() const { return Vector3(R[0], R[3], R[6]); }
    Vector3 UpVector()    const { return Vector3(R[1], R[4], R[7]); }
    // Roblox cameras/parts look down local -Z by convention
    Vector3 LookVector()  const { return Vector3(-R[2], -R[5], -R[8]); }

    // builds a rotation from yaw (around world Y) + pitch (around da
    // RESULTING local X, applied after yaw — standard FPS-camera
    // convention, yaw turns you left/right, pitch tilts up/down
    // relative to wherever yaw just pointed you). NOT da same ting as
    // real Roblox's CFrame.Angles/fromEulerAnglesXYZ (different axis
    // order, different convention) — dis is purpose-built for
    // CameraController, dont reach for it as a general Euler helper.
    // Composed via da existing operator* instead of hand-deriving da
    // combined 3x3 matrix — less room for a sign-flip typo dat way.
    static CFrame FromYawPitch(float Yaw, float Pitch, const Vector3& Pos) {
        float Cy = std::cos(Yaw),   Sy = std::sin(Yaw);
        float Cp = std::cos(Pitch), Sp = std::sin(Pitch);

        float RotYMat[9] = {  Cy, 0, Sy,
                                0, 1,  0,
                              -Sy, 0, Cy };
        float RotXMat[9] = { 1,  0,   0,
                              0, Cp, -Sp,
                              0, Sp,  Cp };

        CFrame RotY(Vector3(), RotYMat);
        CFrame RotX(Vector3(), RotXMat);
        CFrame Out = RotY * RotX;
        Out.Position = Pos;
        return Out;
    }

    std::string ToString() const {
        return "CFrame(" + Position.ToString() + ")";
    }

    // Returns approximate rotation difference in radians (0..pi)
    // Useful for detecting significant rotation changes for teleport logic
    float RotationDifference(const CFrame& other) const {
        // Create quaternions from both rotation matrices
        btMatrix3x3 MatA(
            R[0], R[1], R[2],
            R[3], R[4], R[5],
            R[6], R[7], R[8]
        );
        btMatrix3x3 MatB(
            other.R[0], other.R[1], other.R[2],
            other.R[3], other.R[4], other.R[5],
            other.R[6], other.R[7], other.R[8]
        );

        btQuaternion QA, QB;
        MatA.getRotation(QA);
        MatB.getRotation(QB);

        // Angle between two quaternions
        float Dot = QA.dot(QB);
        Dot = std::clamp(Dot, -1.0f, 1.0f);
        float Angle = 2.0f * std::acos(std::abs(Dot)); // angle in radians

        return Angle;
    }
};

SLATE_CTYPE_BEGIN(CFrame, "CFrame")
    Lua.new_usertype<CFrame>("CFrame",
        sol::constructors<CFrame(), CFrame(const Vector3&)>(),
        "Position",           &CFrame::Position,
        "PointToWorldSpace",  &CFrame::PointToWorldSpace,
        "PointToObjectSpace", &CFrame::PointToObjectSpace,
        "LookVector",         &CFrame::LookVector,
        "RightVector",        &CFrame::RightVector,
        "UpVector",           &CFrame::UpVector,
        sol::meta_function::addition,       &CFrame::operator+,
        sol::meta_function::multiplication, &CFrame::operator*,
        sol::meta_function::equal_to,       &CFrame::operator==,
        sol::meta_function::to_string,      &CFrame::ToString,
        "identity", &CFrame::Identity
    );
    // NOT real Roblox's CFrame.Angles/fromEulerAnglesXYZ (different
    // convention/axis order) — dis is our own yaw-den-pitch build,
    // already used internally by CameraController, just exposed here
    // too since a script legitimately needs it (facing a walking
    // character toward its movement direction). Naming it
    // "fromYawPitch" instead of pretending to match real Roblox's API
    // on purpose, since da semantics genuinely arent da same ting
    sol::table CFrameTbl = Lua["CFrame"];
    CFrameTbl.set_function("fromYawPitch", &CFrame::FromYawPitch);
SLATE_CTYPE_END()