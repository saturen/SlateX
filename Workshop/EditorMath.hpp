/*
    SlateX - 2026
*/
#pragma once
#include "../Engine/Math/Vector3.hpp"
#include "../Engine/Math/CFrame.hpp"
#include <cmath>

// EditorMath — projection helpers shared by viewport picking and gizmo
// drawing. Everything reads the same view-projection Renderer::RenderScene
// drew this frame with (Renderer::GetViewProj), so gizmos/picking can
// never disagree with what's actually on screen.
namespace EditorMath {

// view-projection is column-major float[16] — same layout Renderer's
// MatMul/Perspective/LookAt write (element = M[col*4 + row])
struct Projected {
    bool  Ok;
    float X, Y;   // screen pixels
};

inline Projected ProjectToScreen(const float* VP, const Vector3& P, float W, float H) {
    float Cx = VP[0] * P.X + VP[4] * P.Y + VP[8]  * P.Z + VP[12];
    float Cy = VP[1] * P.X + VP[5] * P.Y + VP[9]  * P.Z + VP[13];
    float Cw = VP[3] * P.X + VP[7] * P.Y + VP[11] * P.Z + VP[15];
    if (Cw <= 1e-5f) return { false, 0.f, 0.f };   // behind the camera
    float NdX = Cx / Cw, NdY = Cy / Cw;
    return { true, (NdX * 0.5f + 0.5f) * W, (1.f - (NdY * 0.5f + 0.5f)) * H };
}

// picking ray through a pixel, built straight from the Camera's basis
// vectors + FOV (the same terms Renderer::BuildViewProj uses) — no
// matrix inversion needed anywhere
inline Vector3 RayDirectionFromPixel(const CFrame& Cam, float FovYDeg, float Aspect,
                                     float Px, float Py, float W, float H) {
    float U = 2.f * Px / W - 1.f;
    float V = 1.f - 2.f * Py / H;
    float TanHalf = std::tan(FovYDeg * 3.14159265f / 180.f * 0.5f);
    return (Cam.LookVector()
            + Cam.RightVector() * (U * TanHalf * Aspect)
            + Cam.UpVector()    * (V * TanHalf)).Normalized();
}

// slab test, ray already transformed into the box's LOCAL space.
// D doesn't need to be normalized — T comes back in units of |D|.
inline float RayBoxLocal(const Vector3& O, const Vector3& D, const Vector3& Half) {
    float TMin = 0.f, TMax = 1e9f;
    const float* O3 = &O.X;
    const float* D3 = &D.X;
    const float* H3 = &Half.X;
    for (int i = 0; i < 3; i++) {
        if (std::fabs(D3[i]) < 1e-8f) {
            if (std::fabs(O3[i]) > H3[i]) return -1.f;   // parallel and outside the slab
            continue;
        }
        float T1 = (-H3[i] - O3[i]) / D3[i];
        float T2 = ( H3[i] - O3[i]) / D3[i];
        if (T1 > T2) { float Tmp = T1; T1 = T2; T2 = Tmp; }
        if (T1 > TMin) TMin = T1;
        if (T2 < TMax) TMax = T2;
        if (TMin > TMax) return -1.f;
    }
    return TMin;
}

// axis-angle rotation as a rotation-only CFrame (position = origin).
// CFrame has no general axis-angle constructor — FromYawPitch is
// purpose-built for the camera (yaw-then-pitch, see CFrame.hpp) — so
// the rotate tool composes its world-axis delta through here instead.
// Standard right-handed Rodrigues matrix written straight into CFrame's
// row-major R[] layout (M[i][j] = R[i*3+j]; PointToWorldSpace applies
// M*v and operator* chains M_this*M_other, see CFrame.hpp)
inline CFrame AxisAngleCFrame(const Vector3& AxisUnit, float Rad) {
    Vector3 A = AxisUnit.Normalized();
    float C = std::cos(Rad), S = std::sin(Rad), T = 1.f - C;
    float x = A.X, y = A.Y, z = A.Z;
    float M[9] = {
        T*x*x + C,   T*x*y - S*z,   T*x*z + S*y,
        T*x*y + S*z, T*y*y + C,     T*y*z - S*x,
        T*x*z - S*y, T*y*z + S*x,   T*z*z + C,
    };
    return CFrame(Vector3(), M);
}

// rotate a CFrame about a WORLD axis through Pivot — the delta rotation
// is composed on the LEFT (Delta * F), i.e. the axis stays fixed in
// world space, which is what the rotate rings orbit. Only points lying
// on the axis stay put, so F.Position is re-anchored to where the axis
// carries it
inline CFrame RotateCFrameAboutWorldAxis(const CFrame& F, const Vector3& AxisUnit,
                                         float Rad, const Vector3& Pivot) {
    CFrame Rot = AxisAngleCFrame(AxisUnit, Rad);
    CFrame Out = Rot * F;                                               // RD * F.R
    Out.Position = Pivot + Rot.PointToWorldSpace(F.Position - Pivot);  // P + RD*(F.Pos - P)
    return Out;
}

// wrap an angle to [-pi, pi] — ring-drag deltas can wind past a full
// turn and the sign-preserving snap wants the short way round
inline float WrapAngle(float Rad) {
    return std::remainder(Rad, 6.2831853f);
}

} // namespace EditorMath
