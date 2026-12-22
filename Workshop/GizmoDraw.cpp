/*
    SlateX - 2026
*/
#include "App.hpp"
#include "EditorMath.hpp"
#include <imgui.h>
#include "../Engine/FemkaDM/DataModel.hpp"
#include "../Engine/FemkaDM/Workspace.hpp"
#include "../Engine/FemkaDM/Camera.hpp"
#include "../Engine/FemkaDM/BasePart.hpp"
#include "../Engine/FemkaDM/Model.hpp"
#include "../Engine/FemkaDM/PVInstance.hpp"
#include "../Engine/Input/InputService.hpp"
#include "../Rendering/Renderer.hpp"
#include <algorithm>
#include <cmath>

namespace {

constexpr float kArrowLen   = 4.f;    // studs
constexpr float kHoverPx    = 11.f;
constexpr float kMinArrowPx = 24.f;   // below this the axis is too foreshortened to grab
constexpr float kRingPx      = 44.f;  // rotate ring major semi-axis on screen, fixed size like Studio
constexpr int   kRingSamples = 40;    // polyline points per ring
constexpr float kScaleHalfPx = 6.f;   // scale handle half-size on screen
constexpr float kMinSize     = 0.05f; // scale never shrinks an axis below this

ImU32 AxisColor(int Axis, bool Hovered) {
    switch (Axis) {
    case 0:  return Hovered ? IM_COL32(255, 110, 100, 255) : IM_COL32(215,  80,  70, 220);
    case 1:  return Hovered ? IM_COL32(130, 255, 130, 255) : IM_COL32( 90, 210,  90, 220);
    default: return Hovered ? IM_COL32(120, 170, 255, 255) : IM_COL32( 80, 130, 235, 220);
    }
}

Vector3 AxisVector(const CFrame& Cf, int Axis) {
    switch (Axis) {
    case 0:  return Cf.RightVector();
    case 1:  return Cf.UpVector();
    default: return Cf.LookVector() * -1.f;   // +Z of the pivot = back
    }
}

bool MouseInViewport(const WorkshopApp& A) {
    const ImGuiIO& IO = ImGui::GetIO();
    return A.m_viewportValid &&
           IO.MousePos.x >= A.m_viewportMinX && IO.MousePos.x <= A.m_viewportMaxX &&
           IO.MousePos.y >= A.m_viewportMinY && IO.MousePos.y <= A.m_viewportMaxY;
}

float DistToSegment(ImVec2 P, ImVec2 A, ImVec2 B) {
    ImVec2 AB(B.x - A.x, B.y - A.y);
    ImVec2 AP(P.x - A.x, P.y - A.y);
    float Len2 = AB.x * AB.x + AB.y * AB.y;
    float T = Len2 > 1e-5f ? (AP.x * AB.x + AP.y * AB.y) / Len2 : 0.f;
    T = std::clamp(T, 0.f, 1.f);
    float Cx = A.x + AB.x * T, Cy = A.y + AB.y * T;
    return std::sqrt((P.x - Cx) * (P.x - Cx) + (P.y - Cy) * (P.y - Cy));
}

// --- rotate ring helpers ---

// screen frame of the ring for Axis: the pivot's projection plus the
// per-stud screen offsets of the two in-plane axes (u = next axis,
// v = the one after, so u x v IS the ring's rotation axis and the angle
// below spins the same way RotateCFrameAboutWorldAxis does). Built from
// the START pivot so the calibration freezes at grab time, same trick
// the move drag plays with s_dragStartPos
struct RingFrame {
    bool   Ok;
    ImVec2 S0, U2, V2;   // pivot on screen + px-per-stud along u and v
};

RingFrame RingScreenFrame(const float* VP, float VW, float VH, ImVec2 Off,
                          const CFrame& Pivot, int Axis) {
    int U = (Axis + 1) % 3, V = (Axis + 2) % 3;
    auto P0 = EditorMath::ProjectToScreen(VP, Pivot.Position, VW, VH);
    auto Pu = EditorMath::ProjectToScreen(VP, Pivot.Position + AxisVector(Pivot, U), VW, VH);
    auto Pv = EditorMath::ProjectToScreen(VP, Pivot.Position + AxisVector(Pivot, V), VW, VH);
    if (!P0.Ok || !Pu.Ok || !Pv.Ok) return { false, ImVec2(), ImVec2(), ImVec2() };
    return { true,
             ImVec2(P0.X + Off.x, P0.Y + Off.y),
             ImVec2(Pu.X - P0.X,  Pu.Y - P0.Y),
             ImVec2(Pv.X - P0.X,  Pv.Y - P0.Y) };
}

// where the cursor sits in the ring plane, as an angle from u toward v.
// The plane point at parameter t lands on screen at cos t * U2 + sin t * V2,
// so solving that 2x2 for the cursor's offset recovers (cos t, sin t)
// directly — atan2 finishes the job, no ellipse fitting anywhere
float RingPlaneAngle(const RingFrame& F, ImVec2 Mouse) {
    ImVec2 M(Mouse.x - F.S0.x, Mouse.y - F.S0.y);
    float UU = F.U2.x * F.U2.x + F.U2.y * F.U2.y;
    float VV = F.V2.x * F.V2.x + F.V2.y * F.V2.y;
    if (UU < 1e-6f || VV < 1e-6f) return 0.f;
    float Mu = (M.x * F.U2.x + M.y * F.U2.y) / UU;
    float Mv = (M.x * F.V2.x + M.y * F.V2.y) / VV;
    return std::atan2(Mv, Mu);
}

// a near-edge-on ring squashes u and v onto almost the same screen
// line and the solve above goes unstable — such rings still draw, they
// just refuse to be grabbed
bool RingPlaneUsable(const RingFrame& F) {
    float Cross = F.U2.x * F.V2.y - F.U2.y * F.V2.x;
    float Lu = std::sqrt(F.U2.x * F.U2.x + F.U2.y * F.U2.y);
    float Lv = std::sqrt(F.V2.x * F.V2.x + F.V2.y * F.V2.y);
    return std::fabs(Cross) > 0.05f * Lu * Lv;
}

// drag session — file-local on purpose: one editor, one drag at a time
enum class DragMode { None, Move, Scale, Rotate };
DragMode s_dragMode = DragMode::None;
int     s_dragAxis = -1;
Vector3 s_dragStartPos;
Vector3 s_dragStartSize;   // scale: full Size at grab — the drag stays absolute
ImVec2  s_dragGrabMouse;   // scale: cursor at grab, delta measured from there
float   s_dragScaleSign = 1.f;   // scale: +1 grabbed the +face, -1 the -face
CFrame  s_dragStartPivot;
float   s_dragGrabAngle;   // rotate: cursor angle in the ring plane at grab
bool    s_prevLmb = false;

// projections come back in RENDER pixel space (0..VW, 0..VH); everything
// drawn gets VOff added so it lands inside the docked Viewport's image
// rect on screen. Hit tests stay in screen space.
void DrawBoxCorners(ImDrawList* DL, const float* VP, float VW, float VH, ImVec2 Off,
                    const Vector3 Corners[8], ImU32 Col) {
    // corner index is a bit pattern (bit2 = X sign, bit1 = Y, bit0 = Z),
    // so every edge below differs in exactly one bit
    static const int Edges[12][2] = {
        {0,1},{1,3},{3,2},{2,0}, {4,5},{5,7},{7,6},{6,4}, {0,4},{1,5},{2,6},{3,7}
    };
    ImVec2 S[8];
    for (int i = 0; i < 8; i++) {
        auto P = EditorMath::ProjectToScreen(VP, Corners[i], VW, VH);
        if (!P.Ok) return;   // a corner went behind the camera — skip the box entirely
        S[i] = ImVec2(P.X + Off.x, P.Y + Off.y);
    }
    for (auto& E : Edges) DL->AddLine(S[E[0]], S[E[1]], Col, 2.f);
}

void DrawPartBox(ImDrawList* DL, const float* VP, float VW, float VH, ImVec2 Off,
                 BasePart& Part, ImU32 Col) {
    CFrame Cf = Part.GetCFrame();
    Vector3 Half = Part.GetSize() * 0.5f;
    Vector3 Corners[8];
    int i = 0;
    for (int sx = -1; sx <= 1; sx += 2)
        for (int sy = -1; sy <= 1; sy += 2)
            for (int sz = -1; sz <= 1; sz += 2)
                Corners[i++] = Cf.PointToWorldSpace(Vector3(Half.X * sx, Half.Y * sy, Half.Z * sz));
    DrawBoxCorners(DL, VP, VW, VH, Off, Corners, Col);
}

// Px/Py are pixels INSIDE the viewport image (0..VW, 0..VH), screen
// coords minus the image origin
InstanceRef PickPartUnderMouse(float Px, float Py, float VW, float VH) {
    auto Ws = DataModel::GetWorkspace();
    if (!Ws) return nullptr;
    auto Cam = Ws->GetCamera();
    if (!Cam) return nullptr;

    CFrame Cf = Cam->GetCFrame();
    Vector3 RayO = Cf.Position;
    Vector3 RayD = EditorMath::RayDirectionFromPixel(Cf, Cam->GetFieldOfView(),
                                                     VW / VH, Px, Py, VW, VH);

    InstanceRef Best;
    float BestT = 1e9f;
    for (auto& Desc : Ws->GetDescendants()) {
        auto Part = std::dynamic_pointer_cast<BasePart>(Desc);
        if (!Part) continue;
        CFrame PCf = Part->GetCFrame();
        // transform the ray into the part's local space; the direction is
        // pushed through PointToObjectSpace at TWO points so the position
        // subtraction cancels out and only the rotation applies
        Vector3 O = PCf.PointToObjectSpace(RayO);
        Vector3 D = PCf.PointToObjectSpace(RayO + RayD) - O;
        float T = EditorMath::RayBoxLocal(O, D, Part->GetSize() * 0.5f);
        if (T >= 0.f && T < BestT) { BestT = T; Best = Part; }
    }
    return Best;
}

} // namespace

void DrawGizmos() {
    auto& A = WorkshopApp::Get();
    if (A.m_screen != WorkshopScreen::Editor || !A.m_viewportValid) return;
    auto Ws = DataModel::GetWorkspace();
    if (!Ws) return;

    // the image rect on screen + its size in render pixels
    float VW = A.m_viewportMaxX - A.m_viewportMinX;
    float VH = A.m_viewportMaxY - A.m_viewportMinY;
    ImVec2 VOff(A.m_viewportMinX, A.m_viewportMinY);

    // GetViewProj reflects the last BuildViewProj, which GetViewportFrame
    // just ran at the FBO's dims — exactly what the image on screen shows
    const float* VP = Renderer::Get().GetViewProj();

    ImDrawList* DL = ImGui::GetForegroundDrawList();
    DL->PushClipRect(ImVec2(A.m_viewportMinX, A.m_viewportMinY),
                     ImVec2(A.m_viewportMaxX, A.m_viewportMaxY), true);

    const ImU32 BoxCol = IM_COL32(120, 180, 255, 220);

    // selection box, in every tool (Studio behaves the same)
    if (A.m_selBox && A.m_selBox->GetAdornee() && !A.m_selBox->GetAdornee()->IsDestroyed()) {
        InstanceRef Adornee = A.m_selBox->GetAdornee();
        if (auto Part = std::dynamic_pointer_cast<BasePart>(Adornee)) {
            DrawPartBox(DL, VP, VW, VH, VOff, *Part, BoxCol);
        } else if (auto M = std::dynamic_pointer_cast<Model>(Adornee)) {
            // world-axis bounding box over every descendant part — v1
            // honest; a rotated OBB hull arrives with the rotate tool
            bool Any = false;
            Vector3 Mn(1e9f, 1e9f, 1e9f), Mx(-1e9f, -1e9f, -1e9f);
            for (auto& D : M->GetDescendants()) {
                auto P = std::dynamic_pointer_cast<BasePart>(D);
                if (!P) continue;
                CFrame Cf = P->GetCFrame();
                Vector3 Half = P->GetSize() * 0.5f;
                for (int sx = -1; sx <= 1; sx += 2)
                    for (int sy = -1; sy <= 1; sy += 2)
                        for (int sz = -1; sz <= 1; sz += 2) {
                            Vector3 Cw = Cf.PointToWorldSpace(
                                Vector3(Half.X * sx, Half.Y * sy, Half.Z * sz));
                            Mn = Vector3(std::min(Mn.X, Cw.X), std::min(Mn.Y, Cw.Y), std::min(Mn.Z, Cw.Z));
                            Mx = Vector3(std::max(Mx.X, Cw.X), std::max(Mx.Y, Cw.Y), std::max(Mx.Z, Cw.Z));
                            Any = true;
                        }
            }
            if (Any) {
                Vector3 Corners[8];
                int i = 0;
                for (int sx = -1; sx <= 1; sx += 2)
                    for (int sy = -1; sy <= 1; sy += 2)
                        for (int sz = -1; sz <= 1; sz += 2)
                            Corners[i++] = Vector3(
                                sx > 0 ? Mx.X : Mn.X,
                                sy > 0 ? Mx.Y : Mn.Y,
                                sz > 0 ? Mx.Z : Mn.Z);
                DrawBoxCorners(DL, VP, VW, VH, VOff, Corners, BoxCol);
            }
        }
    }

    // tool handles + viewport click/drag input
    InstanceRef Adornee = A.m_handles ? A.m_handles->GetAdornee() : nullptr;
    auto PV = std::dynamic_pointer_cast<PVInstance>(Adornee);
    ImGuiIO& IO = ImGui::GetIO();
    bool Lmb = InputService::Get().IsMouseButtonDown(1);
    bool LmbEdge = Lmb && !s_prevLmb;
    bool LmbRelease = !Lmb && s_prevLmb;
    s_prevLmb = Lmb;

    // hover pass — one handle family per tool: Move keeps the arrows,
    // Scale puts a square on EVERY face center (both sides per axis),
    // Rotate draws rings around the pivot. Select draws nothing here
    // (just the selection box above), and a Model under Scale has no
    // Size to scale, so it gets no handles either
    int HoverAxis = -1;
    float HoverSign = 1.f;   // scale only: which face the hover sits on
    float BestD = kHoverPx;
    if (PV && !Adornee->IsDestroyed() && MouseInViewport(A)) {
        CFrame Pivot = PV->GetPivot();
        auto Part = std::dynamic_pointer_cast<BasePart>(Adornee);

        if (A.m_tool == WorkshopTool::Move) {
            auto P0 = EditorMath::ProjectToScreen(VP, Pivot.Position, VW, VH);
            if (P0.Ok) {
                ImVec2 S0(P0.X + VOff.x, P0.Y + VOff.y);
                for (int Axis = 0; Axis < 3; Axis++) {
                    auto P1 = EditorMath::ProjectToScreen(
                        VP, Pivot.Position + AxisVector(Pivot, Axis) * kArrowLen, VW, VH);
                    if (!P1.Ok) continue;
                    ImVec2 S1(P1.X + VOff.x, P1.Y + VOff.y);
                    float Len = std::sqrt((S1.x - S0.x) * (S1.x - S0.x) + (S1.y - S0.y) * (S1.y - S0.y));
                    if (Len < kMinArrowPx) continue;
                    ImVec2 Dir((S1.x - S0.x) / Len, (S1.y - S0.y) / Len);
                    ImVec2 Base(S0.x + Dir.x * (Len - 14.f), S0.y + Dir.y * (Len - 14.f));

                    float D = DistToSegment(IO.MousePos, S0, Base);
                    bool Hover = D < BestD;
                    if (Hover) { BestD = D; HoverAxis = Axis; }

                    ImU32 Col = AxisColor(Axis, Hover);
                    DL->AddLine(S0, Base, Col, Hover ? 4.f : 2.5f);
                    ImVec2 Perp(-Dir.y, Dir.x);
                    DL->AddTriangleFilled(S1,
                        ImVec2(Base.x + Perp.x * 6.f, Base.y + Perp.y * 6.f),
                        ImVec2(Base.x - Perp.x * 6.f, Base.y - Perp.y * 6.f), Col);
                }
            }
        } else if (A.m_tool == WorkshopTool::Scale && Part) {
            // one square per FACE — both sides of every axis, six handles.
            // The face normal against the camera splits front from back:
            // back squares draw dimmed so depth still reads, and when two
            // handles overlap on screen (axis pointing at the camera) the
            // front one always wins the pick. Grabbing either face scales
            // toward it with the opposite face pinned
            Vector3 Half = Part->GetSize() * 0.5f;
            const float* H = &Half.X;
            auto Cam = Ws->GetCamera();
            Vector3 CamPos = Cam ? Cam->GetCFrame().Position : Pivot.Position;
            struct FaceHandle { ImVec2 S; int Axis; float Sign; bool Facing; float Dist; };
            FaceHandle FH[6];
            int NF = 0;
            for (int Axis = 0; Axis < 3; Axis++) {
                Vector3 AxisW = AxisVector(Pivot, Axis);
                for (float Sgn : { +1.f, -1.f }) {
                    Vector3 Handle = Pivot.Position + AxisW * (H[Axis] * Sgn);
                    auto P = EditorMath::ProjectToScreen(VP, Handle, VW, VH);
                    if (!P.Ok) continue;
                    ImVec2 S(P.X + VOff.x, P.Y + VOff.y);
                    float Dx = IO.MousePos.x - S.x, Dy = IO.MousePos.y - S.y;
                    Vector3 Nrm = AxisW * Sgn;
                    Vector3 ToCam = CamPos - Handle;
                    FH[NF++] = { S, Axis, Sgn,
                                 Nrm.X * ToCam.X + Nrm.Y * ToCam.Y + Nrm.Z * ToCam.Z > 0.f,
                                 std::sqrt(Dx * Dx + Dy * Dy) };
                }
            }
            // pick: nearest front face in range, else nearest back face in
            // range — looking straight down an axis never grabs the hidden
            // far handle by accident
            int WinF = -1, WinB = -1;
            float BestF = kHoverPx, BestB = kHoverPx;
            for (int i = 0; i < NF; i++) {
                if (FH[i].Facing) { if (FH[i].Dist < BestF) { BestF = FH[i].Dist; WinF = i; } }
                else              { if (FH[i].Dist < BestB) { BestB = FH[i].Dist; WinB = i; } }
            }
            int Win = WinF >= 0 ? WinF : WinB;
            if (Win >= 0) { HoverAxis = FH[Win].Axis; HoverSign = FH[Win].Sign; }

            // draw the far side first so a near square lands on top when
            // both project onto the same spot
            for (int Pass = 0; Pass < 2; Pass++) {
                for (int i = 0; i < NF; i++) {
                    if ((FH[i].Facing ? 1 : 0) != Pass) continue;
                    bool Hover = (i == Win);
                    float R = Hover ? kScaleHalfPx + 1.f : kScaleHalfPx;
                    ImU32 Col = AxisColor(FH[i].Axis, Hover);
                    if (!FH[i].Facing && !Hover)
                        Col = (Col & ~IM_COL32_A_MASK) | IM_COL32(0, 0, 0, 80);
                    DL->AddRectFilled(ImVec2(FH[i].S.x - R, FH[i].S.y - R),
                                      ImVec2(FH[i].S.x + R, FH[i].S.y + R), Col);
                    DL->AddRect(ImVec2(FH[i].S.x - R, FH[i].S.y - R),
                                ImVec2(FH[i].S.x + R, FH[i].S.y + R),
                                IM_COL32(0, 0, 0, 110));
                }
            }
        } else if (A.m_tool == WorkshopTool::Rotate) {
            // three rings around the pivot, one per pivot-basis axis —
            // world axes for unrotated pivots, the part's own tilted
            // axes otherwise. Fixed screen size: the world radius is
            // solved per frame so the projected major semi-axis is kRingPx
            for (int Axis = 0; Axis < 3; Axis++) {
                RingFrame F = RingScreenFrame(VP, VW, VH, VOff, Pivot, Axis);
                if (!F.Ok) continue;
                int U = (Axis + 1) % 3, V = (Axis + 2) % 3;
                Vector3 Uv = AxisVector(Pivot, U);
                Vector3 Vv = AxisVector(Pivot, V);
                float UU = F.U2.x * F.U2.x + F.U2.y * F.U2.y;
                float VV = F.V2.x * F.V2.x + F.V2.y * F.V2.y;
                float UV = F.U2.x * F.V2.x + F.U2.y * F.V2.y;
                // largest singular value of the {U2,V2} screen map — the
                // projected major semi-axis per stud of world radius
                float Smax = std::sqrt(0.5f * (UU + VV)
                    + std::sqrt(std::max(0.f, 0.25f * (UU - VV) * (UU - VV) + UV * UV)));
                if (Smax < 1e-4f) continue;
                float Rw = kRingPx / Smax;

                ImVec2 S[kRingSamples];
                bool Whole = true;
                for (int i = 0; i < kRingSamples; i++) {
                    float Ang = float(i) * (6.2831853f / float(kRingSamples));
                    auto P = EditorMath::ProjectToScreen(
                        VP, Pivot.Position + (Uv * std::cos(Ang) + Vv * std::sin(Ang)) * Rw, VW, VH);
                    if (!P.Ok) { Whole = false; break; }   // a sample went behind the camera
                    S[i] = ImVec2(P.X + VOff.x, P.Y + VOff.y);
                }
                if (!Whole) continue;   // skip the ring entirely, same rule as DrawBoxCorners

                if (RingPlaneUsable(F)) {
                    float D = 1e9f;
                    for (int i = 0; i < kRingSamples; i++)
                        D = std::min(D, DistToSegment(IO.MousePos, S[i], S[(i + 1) % kRingSamples]));
                    bool Hover = D < BestD;
                    if (Hover) { BestD = D; HoverAxis = Axis; }

                    DL->AddPolyline(S, kRingSamples, AxisColor(Axis, Hover),
                                    ImDrawFlags_Closed, Hover ? 3.f : 2.f);
                } else {
                    DL->AddPolyline(S, kRingSamples, AxisColor(Axis, false),
                                    ImDrawFlags_Closed, 1.5f);
                }
            }
        }
    }

    // click: one edge block for every tool — grab the hovered handle
    // (its kind follows the tool the hover pass ran for), otherwise pick
    // under the cursor. Grabbing a handle suppresses the pick
    if (LmbEdge && A.m_viewportHovered && MouseInViewport(A)) {
        if (A.m_refPickActive) {
            // reference-pick session: a clicked part is ASSIGNED to the
            // aimed property, not selected. Empty space leaves the
            // session running so a miss doesn't kill it
            auto Hit = PickPartUnderMouse(IO.MousePos.x - VOff.x, IO.MousePos.y - VOff.y, VW, VH);
            if (Hit) A.AssignRefPick(Hit);
        } else if (HoverAxis >= 0 && PV) {
            s_dragAxis = HoverAxis;
            s_dragStartPivot = PV->GetPivot();
            s_dragStartPos = s_dragStartPivot.Position;
            if (A.m_tool == WorkshopTool::Scale) {
                s_dragMode = DragMode::Scale;
                s_dragStartSize = std::dynamic_pointer_cast<BasePart>(Adornee)->GetSize();
                s_dragGrabMouse = IO.MousePos;
                s_dragScaleSign = HoverSign;   // which face the drag owns
            } else if (A.m_tool == WorkshopTool::Rotate) {
                s_dragMode = DragMode::Rotate;
                s_dragGrabAngle = RingPlaneAngle(
                    RingScreenFrame(VP, VW, VH, VOff, s_dragStartPivot, s_dragAxis), IO.MousePos);
            } else {
                s_dragMode = DragMode::Move;
                s_dragGrabMouse = IO.MousePos;   // absolute-from-grab: the
                                                 // drag derives everything
                                                 // from total cursor travel
            }
        } else {
            A.Select(PickPartUnderMouse(IO.MousePos.x - VOff.x, IO.MousePos.y - VOff.y, VW, VH));
        }
    }
    if (LmbRelease && s_dragMode != DragMode::None) {
        DragMode Done = s_dragMode;
        s_dragMode = DragMode::None;
        A.MarkDirty();
        A.Log(Done == DragMode::Scale ? "Scaled selection"
            : Done == DragMode::Rotate ? "Rotated selection" : "Moved selection");
    }

    if (s_dragMode != DragMode::None && Lmb && PV && !Adornee->IsDestroyed()) {
        if (s_dragMode == DragMode::Move) {
            // slide along the screen-projected grab axis. The math is
            // ABSOLUTE from the grab: total cursor travel along the axis,
            // never the per-frame delta — BeginFrame zeroes that every
            // frame, so snapping it per frame made the part jitter between
            // 0 and a full step. Snap applies to the scalar distance along
            // the axis, not per component, so directions can't distort
            Vector3 Axis = AxisVector(s_dragStartPivot, s_dragAxis);
            auto P0 = EditorMath::ProjectToScreen(VP, s_dragStartPos, VW, VH);
            auto P1 = EditorMath::ProjectToScreen(VP, s_dragStartPos + Axis * kArrowLen, VW, VH);
            if (P0.Ok && P1.Ok) {
                ImVec2 D(P1.X - P0.X, P1.Y - P0.Y);
                float Len = std::sqrt(D.x * D.x + D.y * D.y);
                if (Len > 2.f) {
                    ImVec2 Dir(D.x / Len, D.y / Len);
                    float MovePx = (IO.MousePos.x - s_dragGrabMouse.x) * Dir.x
                                 + (IO.MousePos.y - s_dragGrabMouse.y) * Dir.y;
                    float Studs = MovePx * (kArrowLen / Len);
                    if (A.m_snapLinear && A.m_snapStep > 0.f)
                        Studs = std::floor(Studs / A.m_snapStep + 0.5f) * A.m_snapStep;
                    Vector3 NewPos = s_dragStartPos + Axis * Studs;

                    if (auto Part = std::dynamic_pointer_cast<BasePart>(Adornee)) {
                        Part->SetPosition(NewPos);
                    } else {
                        CFrame NewPivot = s_dragStartPivot;
                        NewPivot.Position = NewPos;
                        PV->PivotTo(NewPivot);   // Model: whole subtree moves rigidly
                    }
                }
            }
        } else if (s_dragMode == DragMode::Scale) {
            // face-anchored model (Studio behavior): the grabbed face
            // follows the cursor and the OPPOSITE face stays pinned, so
            // one drag moves one side only. The center compensates by
            // half the size change along the axis. Total cursor travel
            // since the grab keeps the math absolute; snap quantizes the
            // size, and the position eats the rounding so the anchor
            // holds exactly
            auto Part = std::dynamic_pointer_cast<BasePart>(Adornee);
            if (Part) {
                Vector3 Axis = AxisVector(s_dragStartPivot, s_dragAxis);
                auto P0 = EditorMath::ProjectToScreen(VP, s_dragStartPivot.Position, VW, VH);
                auto P1 = EditorMath::ProjectToScreen(VP, s_dragStartPivot.Position + Axis, VW, VH);
                if (P0.Ok && P1.Ok) {
                    ImVec2 D(P1.X - P0.X, P1.Y - P0.Y);
                    float Len = std::sqrt(D.x * D.x + D.y * D.y);
                    if (Len > 1e-4f) {
                        float PxPerStud = Len < 0.5f ? 0.5f : Len;   // sane floor on far/edge-on axes
                        ImVec2 Dir(D.x / Len, D.y / Len);
                        // MovePx is cursor travel along the +axis screen
                        // direction; the grabbed face multiplies it so a
                        // -face drag grows the size when the cursor pulls
                        // the negative way. Whatever the sign, the OPPOSITE
                        // face stays pinned and the center compensates by
                        // half the growth toward the grabbed side
                        float Sgn = s_dragScaleSign;
                        float MovePx = (IO.MousePos.x - s_dragGrabMouse.x) * Dir.x
                                     + (IO.MousePos.y - s_dragGrabMouse.y) * Dir.y;
                        const float* Start = &s_dragStartSize.X;
                        float Want = Start[s_dragAxis] + Sgn * MovePx / PxPerStud;
                        if (A.m_snapLinear && A.m_snapStep > 0.f)
                            Want = std::floor(Want / A.m_snapStep + 0.5f) * A.m_snapStep;
                        if (Want < kMinSize) Want = kMinSize;
                        float Grew = Want - Start[s_dragAxis];
                        Vector3 NewSize = s_dragStartSize;
                        (&NewSize.X)[s_dragAxis] = Want;
                        Part->SetSize(NewSize);   // same write App.cpp InsertPart uses
                        // shift the center by half the growth so the far
                        // face stays exactly where it was
                        Part->SetPosition(s_dragStartPos + Axis * (Grew * 0.5f * Sgn));
                    }
                }
            }
        } else {
            // ring drag: cursor angle in the ring plane now minus at grab,
            // wrapped to the short way round. Snap rounds the magnitude to
            // m_snapAngle degrees and keeps the sign
            Vector3 Axis = AxisVector(s_dragStartPivot, s_dragAxis);
            RingFrame F = RingScreenFrame(VP, VW, VH, VOff, s_dragStartPivot, s_dragAxis);
            if (F.Ok) {
                float Delta = EditorMath::WrapAngle(RingPlaneAngle(F, IO.MousePos) - s_dragGrabAngle);
                if (A.m_snapAngleOn && A.m_snapAngle > 0.f) {
                    float Deg = Delta * (180.f / 3.14159265f);
                    float Mag = std::floor(std::fabs(Deg) / A.m_snapAngle + 0.5f) * A.m_snapAngle;
                    Delta = (Deg < 0.f ? -1.f : 1.f) * Mag * (3.14159265f / 180.f);
                }
                // world-axis rotation through the pivot: the delta goes on
                // the LEFT of the start pivot (EditorMath::
                // RotateCFrameAboutWorldAxis), then the rotation-capable
                // write — SetCFrame for parts (Position-only SetPosition
                // can't carry rotation), PivotTo for models, which rotates
                // the whole subtree about the pivot's axis
                CFrame New = EditorMath::RotateCFrameAboutWorldAxis(
                    s_dragStartPivot, Axis, Delta, s_dragStartPivot.Position);
                if (auto Part = std::dynamic_pointer_cast<BasePart>(Adornee))
                    Part->SetCFrame(New);
                else
                    PV->PivotTo(New);
            }
        }
    } else if (!Lmb) {
        s_dragMode = DragMode::None;
    }

    DL->PopClipRect();
}
