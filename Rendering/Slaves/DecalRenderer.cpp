/*
    SlateX - 2026
*/
#include "DecalRenderer.hpp"
#include "Compiler/ShaderCompiler.hpp"
#include "ShadowMapRenderer.hpp"
#include "../TextureCache.hpp"
#include "../../Engine/FemkaDM/DataModel.hpp"
#include "../../Engine/FemkaDM/Lighting.hpp"
#include "../../Engine/FemkaDM/BasePart.hpp"
#include "../../Engine/FemkaDM/Decal.hpp"
#include "../../Engine/FemkaDM/Shirt.hpp"
#include "../../Engine/FemkaDM/Pants.hpp"
#include "../../Engine/FemkaDM/RenderableRegistry.hpp"

#include <cmath>
#include <algorithm>
#include <iostream>

// face axes in part-local space, indexed by Enum.NormalId value
// (Right=0, Top=1, Back=2, Left=3, Bottom=4, Front=5). U cross V = N
// for every row, so quad winding comes out CCW from outside for free
struct FaceAxes { Vector3 N, U, V; };
static const FaceAxes kFaces[6] = {
    { Vector3( 1, 0, 0), Vector3( 0, 0,-1), Vector3(0, 1, 0) },  // Right
    { Vector3( 0, 1, 0), Vector3(-1, 0, 0), Vector3(0, 0, 1) },  // Top
    { Vector3( 0, 0, 1), Vector3( 1, 0, 0), Vector3(0, 1, 0) },  // Back
    { Vector3(-1, 0, 0), Vector3( 0, 0, 1), Vector3(0, 1, 0) },  // Left
    { Vector3( 0,-1, 0), Vector3(-1, 0, 0), Vector3(0, 0,-1) },  // Bottom
    { Vector3( 0, 0,-1), Vector3(-1, 0, 0), Vector3(0, 1, 0) },  // Front
};

// R6 classic-clothing UV rects, measured off da OFFICIAL 585x559
// templates (create.roblox.com classic clothing downloads) — 64 px
// per stud. Y runs from da TOP of da image, v0 is da top edge
struct UvRect { float U0, V0, U1, V1; };
constexpr float kTplW = 585.f, kTplH = 559.f;
constexpr UvRect MakeRect(float X, float Y, float W, float H) {
    return { X / kTplW, Y / kTplH, (X + W) / kTplW, (Y + H) / kTplH };
}
namespace TorsoRects {
    constexpr UvRect Front = MakeRect(231,  74, 128, 128);
    constexpr UvRect Back  = MakeRect(427,  74, 128, 128);
    constexpr UvRect Right = MakeRect(165,  74,  64, 128);
    constexpr UvRect Left  = MakeRect(361,  74,  64, 128);
    constexpr UvRect Up    = MakeRect(231,   8, 128,  64);
    constexpr UvRect Down  = MakeRect(231, 204, 128,  64);
}
namespace RightLimbRects {
    constexpr UvRect Front = MakeRect(217, 355, 64, 128);
    constexpr UvRect Back  = MakeRect( 85, 355, 64, 128);
    constexpr UvRect Right = MakeRect(151, 355, 64, 128);
    constexpr UvRect Left  = MakeRect( 19, 355, 64, 128);
    constexpr UvRect Up    = MakeRect(217, 289, 64,  64);
    constexpr UvRect Down  = MakeRect(217, 485, 64,  64);
}
namespace LeftLimbRects {
    constexpr UvRect Front = MakeRect(308, 355, 64, 128);
    constexpr UvRect Back  = MakeRect(440, 355, 64, 128);
    constexpr UvRect Right = MakeRect(506, 355, 64, 128);
    constexpr UvRect Left  = MakeRect(374, 355, 64, 128);
    constexpr UvRect Up    = MakeRect(308, 289, 64,  64);
    constexpr UvRect Down  = MakeRect(308, 485, 64,  64);
}
// indexed by NormalId: Right, Top, Back, Left, Bottom, Front
constexpr UvRect kTorsoRects[6] = {
    TorsoRects::Right, TorsoRects::Up, TorsoRects::Back,
    TorsoRects::Left, TorsoRects::Down, TorsoRects::Front
};
constexpr UvRect kRightLimbRects[6] = {
    RightLimbRects::Right, RightLimbRects::Up, RightLimbRects::Back,
    RightLimbRects::Left, RightLimbRects::Down, RightLimbRects::Front
};
constexpr UvRect kLeftLimbRects[6] = {
    LeftLimbRects::Right, LeftLimbRects::Up, LeftLimbRects::Back,
    LeftLimbRects::Left, LeftLimbRects::Down, LeftLimbRects::Front
};

constexpr float kFaceEps    = 0.02f;
constexpr int   kMaxQuads   = 4096;
constexpr int   kVertsPerQuad = 6;
constexpr int   kFloatsPerVert = 12;

static Vector3 MulRot(const CFrame& Cf, const Vector3& V) {
    return Vector3(
        Cf.R[0] * V.X + Cf.R[1] * V.Y + Cf.R[2] * V.Z,
        Cf.R[3] * V.X + Cf.R[4] * V.Y + Cf.R[5] * V.Z,
        Cf.R[6] * V.X + Cf.R[7] * V.Y + Cf.R[8] * V.Z);
}

static void TransformUV(float& U, float& V, float Rad, const Vector2& Scale, const Vector2& Offset) {
    float C = std::cos(Rad), S = std::sin(Rad);
    float X = U - 0.5f, Y = V - 0.5f;
    float Rx = X * C - Y * S;
    float Ry = X * S + Y * C;
    U = Rx * Scale.X + Offset.X + 0.5f;
    V = Ry * Scale.Y + Offset.Y + 0.5f;
}

DecalRenderer& DecalRenderer::Get() {
    static DecalRenderer Instance;
    return Instance;
}

void DecalRenderer::Init() {
    if (m_initialized) return;

    m_program = ShaderCompiler::CompileNamed("Content/shaders/decal.glsl", "vertex", "fragment");
    if (!m_program) {
        std::cerr << "[DecalRenderer] decal.glsl failed to compile — no decals/clothing\n";
        return;
    }

    m_u.ViewProj         = glGetUniformLocation(m_program, "uViewProj");
    m_u.LightViewProj    = glGetUniformLocation(m_program, "uLightViewProj");
    m_u.LightDir         = glGetUniformLocation(m_program, "uLightDir");
    m_u.LightColor       = glGetUniformLocation(m_program, "uLightColor");
    m_u.Ambient          = glGetUniformLocation(m_program, "uAmbient");
    m_u.OutdoorAmbient   = glGetUniformLocation(m_program, "uOutdoorAmbient");
    m_u.Brightness       = glGetUniformLocation(m_program, "uBrightness");
    m_u.ShadowMap        = glGetUniformLocation(m_program, "uShadowMap");
    m_u.ShadowMapCmp     = glGetUniformLocation(m_program, "uShadowMapCmp");
    m_u.ShadowDepthRange = glGetUniformLocation(m_program, "uShadowDepthRange");
    m_u.ShadowTexelWorld = glGetUniformLocation(m_program, "uShadowTexelWorld");
    m_u.Tex              = glGetUniformLocation(m_program, "uTex");

    glGenVertexArrays(1, &m_vao);
    glGenBuffers(1, &m_vbo);
    glBindVertexArray(m_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glBufferData(GL_ARRAY_BUFFER, (size_t)kMaxQuads * kVertsPerQuad * kFloatsPerVert * sizeof(float),
                 nullptr, GL_STREAM_DRAW);

    constexpr GLsizei Stride = kFloatsPerVert * sizeof(float);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, Stride, (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, Stride, (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, Stride, (void*)(6 * sizeof(float)));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, Stride, (void*)(8 * sizeof(float)));
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, Stride, (void*)(11 * sizeof(float)));

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    m_initialized = true;
    std::cout << "[DecalRenderer] Ready\n";
}

void DecalRenderer::Shutdown() {
    if (m_vao) glDeleteVertexArrays(1, &m_vao);
    if (m_vbo) glDeleteBuffers(1, &m_vbo);
    if (m_program) glDeleteProgram(m_program);
    m_vao = m_vbo = m_program = 0;
    m_stream.clear();
    m_runs.clear();
    m_initialized = false;
    std::cout << "[DecalRenderer] Shutdown\n";
}

namespace {

struct Quad {
    float V[kVertsPerQuad * kFloatsPerVert];
    GLuint Tex;
    int   Sort;
};

static void PushQuad(std::vector<Quad>& Out,
                     const CFrame& Cf, const Vector3& Sz,
                     int Face, const UvRect& Rect,
                     const Vector2& UvOffset, const Vector2& UvScale, float RotDeg,
                     const Color3& Tint, float Alpha, GLuint Tex, int Sort) {
    if (Out.size() >= (size_t)kMaxQuads || !Tex || Alpha <= 0.001f) return;

    const FaceAxes& F = kFaces[Face & 7];
    float Hn = 0.5f * (std::fabs(F.N.X) * Sz.X + std::fabs(F.N.Y) * Sz.Y + std::fabs(F.N.Z) * Sz.Z);
    float Hu = 0.5f * (std::fabs(F.U.X) * Sz.X + std::fabs(F.U.Y) * Sz.Y + std::fabs(F.U.Z) * Sz.Z);
    float Hv = 0.5f * (std::fabs(F.V.X) * Sz.X + std::fabs(F.V.Y) * Sz.Y + std::fabs(F.V.Z) * Sz.Z);
    if (Hn <= 0.f || Hu <= 0.f || Hv <= 0.f) return;

    Vector3 Nw = MulRot(Cf, F.N);
    Vector3 Uw = MulRot(Cf, F.U) * Hu;
    Vector3 Vw = MulRot(Cf, F.V) * Hv;
    Vector3 Center = Cf.Position + Nw * (Hn + kFaceEps);

    Vector3 Corners[kVertsPerQuad] = {
        Center - Uw - Vw,  // A bottom-left
        Center + Uw - Vw,  // B bottom-right
        Center + Uw + Vw,  // C top-right
        Center - Uw - Vw,  // A
        Center + Uw + Vw,  // C
        Center - Uw + Vw,  // D top-left
    };
    float Uv[kVertsPerQuad][2] = {
        { Rect.U0, Rect.V1 }, { Rect.U1, Rect.V1 }, { Rect.U1, Rect.V0 },
        { Rect.U0, Rect.V1 }, { Rect.U1, Rect.V0 }, { Rect.U0, Rect.V0 },
    };

    float Rad = RotDeg * 3.14159265f / 180.f;
    Quad Q;
    Q.Tex = Tex;
    Q.Sort = Sort;
    for (int i = 0; i < kVertsPerQuad; i++) {
        float U = Uv[i][0], V = Uv[i][1];
        if (RotDeg != 0.f || UvScale.X != 1.f || UvScale.Y != 1.f ||
            UvOffset.X != 0.f || UvOffset.Y != 0.f)
            TransformUV(U, V, Rad, UvScale, UvOffset);
        float* D = Q.V + i * kFloatsPerVert;
        D[0] = Corners[i].X; D[1] = Corners[i].Y; D[2] = Corners[i].Z;
        D[3] = Nw.X; D[4] = Nw.Y; D[5] = Nw.Z;
        D[6] = U; D[7] = V;
        D[8] = Tint.R; D[9] = Tint.G; D[10] = Tint.B;
        D[11] = Alpha;
    }
    Out.push_back(Q);
}

// walks a character model's parts and emits clothing quads. Shirt owns
// da torso (Roblox priority rule) + both arms; Pants take da torso only
// when no Shirt exists in da same model, plus both legs
static void PushClothing(std::vector<Quad>& Out, Clothing* Cl) {
    auto Model = Cl->GetParent();
    if (!Model || Model->IsDestroyed()) return;

    bool IsShirt = Cl->IsA("Shirt");
    bool IsPants = Cl->IsA("Pants");
    if (!IsShirt && !IsPants) return;

    std::string Template;
    if (IsShirt) {
        auto* S = dynamic_cast<Shirt*>(Cl);
        if (S) Template = S->GetShirtTemplate();
    } else {
        auto* P = dynamic_cast<Pants*>(Cl);
        if (P) Template = P->GetPantsTemplate();
    }
    GLuint Tex = TextureCache::Get().Get(Template);
    if (!Tex) return;

    bool ShirtOnTorso = false;
    for (auto& Child : Model->GetChildren()) {
        if (Child->IsA("Shirt")) { ShirtOnTorso = true; break; }
    }

    const Color3 Tint = Cl->GetColor3();
    for (auto& Child : Model->GetChildren()) {
        auto Part = std::dynamic_pointer_cast<BasePart>(Child);
        if (!Part) continue;

        float Alpha = (1.f - Part->GetTransparency()) * (1.f - Part->GetLocalTransparencyModifier());
        if (Alpha <= 0.001f) continue;

        const std::string& N = Part->GetName();
        const UvRect* Rects = nullptr;
        if (N == "Torso") {
            if (IsPants && ShirtOnTorso) continue;   // shirt wins da torso
            Rects = kTorsoRects;
        } else if (IsShirt && N == "Right Arm") {
            Rects = kRightLimbRects;
        } else if (IsShirt && N == "Left Arm") {
            Rects = kLeftLimbRects;
        } else if (IsPants && N == "Right Leg") {
            Rects = kRightLimbRects;
        } else if (IsPants && N == "Left Leg") {
            Rects = kLeftLimbRects;
        }
        if (!Rects) continue;

        for (int Face = 0; Face < 6; Face++)
            PushQuad(Out, Part->GetCFrame(), Part->GetSize(), Face, Rects[Face],
                     Vector2(0, 0), Vector2(1, 1), 0.f, Tint, Alpha, Tex, 0);
    }
}

} // namespace

void DecalRenderer::Render(const float* ViewProj4x4) {
    if (!m_initialized) Init();
    if (!m_initialized) return;

    std::vector<Quad> Quads;

    for (const auto& E : RenderableRegistry::Get().Of(RenderableType::Decal)) {
        auto* D = static_cast<Decal*>(E.Obj);
        if (D->IsDestroyed()) continue;
        auto Part = std::dynamic_pointer_cast<BasePart>(D->GetParent());
        if (!Part || Part->IsDestroyed()) continue;
        GLuint Tex = TextureCache::Get().Get(D->GetColorMap());
        if (!Tex) continue;
        float Alpha = (1.f - D->GetTransparency()) * (1.f - D->GetLocalTransparencyModifier());
        PushQuad(Quads, Part->GetCFrame(), Part->GetSize(), D->GetFace(),
                 UvRect{ 0.f, 0.f, 1.f, 1.f },
                 D->GetUVOffset(), D->GetUVScale(), D->GetRotation(),
                 D->GetColor3(), Alpha, Tex, D->GetZIndex());
    }

    for (const auto& E : RenderableRegistry::Get().Of(RenderableType::Clothing)) {
        auto* Cl = static_cast<Clothing*>(E.Obj);
        if (Cl->IsDestroyed()) continue;
        PushClothing(Quads, Cl);
    }

    if (Quads.empty()) return;

    std::stable_sort(Quads.begin(), Quads.end(),
                     [](const Quad& A, const Quad& B) {
                         if (A.Tex != B.Tex) return A.Tex < B.Tex;
                         return A.Sort < B.Sort;
                     });

    m_stream.clear();
    m_stream.reserve(Quads.size() * kVertsPerQuad * kFloatsPerVert);
    m_runs.clear();
    for (size_t i = 0; i < Quads.size(); i++) {
        if (m_runs.empty() || m_runs.back().Tex != Quads[i].Tex)
            m_runs.push_back({ Quads[i].Tex, (GLint)(m_stream.size() / kFloatsPerVert), 0 });
        m_runs.back().Count += kVertsPerQuad;
        m_stream.insert(m_stream.end(), Quads[i].V, Quads[i].V + kVertsPerQuad * kFloatsPerVert);
    }

    glUseProgram(m_program);
    glUniformMatrix4fv(m_u.ViewProj, 1, GL_FALSE, ViewProj4x4);
    glUniformMatrix4fv(m_u.LightViewProj, 1, GL_FALSE, ShadowMapRenderer::Get().GetLightViewProj());

    auto LightingInst = DataModel::GetLighting();
    if (LightingInst) {
        Vector3 SunDir = LightingInst->GetSunDirection();
        Color3  Amb    = LightingInst->GetAmbient();
        Color3  OutAmb = LightingInst->GetOutdoorAmbient();
        glUniform3f(m_u.LightDir, SunDir.X, SunDir.Y, SunDir.Z);
        glUniform3f(m_u.LightColor, 1.f, 1.f, 1.f);
        glUniform3f(m_u.Ambient, Amb.R, Amb.G, Amb.B);
        glUniform3f(m_u.OutdoorAmbient, OutAmb.R, OutAmb.G, OutAmb.B);
        glUniform1f(m_u.Brightness, LightingInst->GetBrightness());
    } else {
        glUniform3f(m_u.LightDir, -0.5f, -1.0f, -0.3f);
        glUniform3f(m_u.LightColor, 1.f, 1.f, 1.f);
        glUniform3f(m_u.Ambient, 0.f, 0.f, 0.f);
        glUniform3f(m_u.OutdoorAmbient, 0.f, 0.f, 0.f);
        glUniform1f(m_u.Brightness, 1.f);
    }

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, ShadowMapRenderer::Get().GetDepthTexture());
    glUniform1i(m_u.ShadowMap, 1);
    glUniform1f(m_u.ShadowDepthRange, ShadowMapRenderer::Get().GetDepthRange());
    glUniform1f(m_u.ShadowTexelWorld, ShadowMapRenderer::Get().GetTexelWorld());
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, ShadowMapRenderer::Get().GetDepthTexture());
    glBindSampler(2, ShadowMapRenderer::Get().GetCmpSampler());
    glUniform1i(m_u.ShadowMapCmp, 2);
    glUniform1i(m_u.Tex, 0);

    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    size_t Bytes = m_stream.size() * sizeof(float);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)Bytes, nullptr, GL_STREAM_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)Bytes, m_stream.data());
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glActiveTexture(GL_TEXTURE0);

    glBindVertexArray(m_vao);
    for (const auto& R : m_runs) {
        glBindTexture(GL_TEXTURE_2D, R.Tex);
        glDrawArrays(GL_TRIANGLES, R.First, R.Count);
    }
    glBindVertexArray(0);

    glDepthMask(GL_TRUE);
    glUseProgram(0);
}
