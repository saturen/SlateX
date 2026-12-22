/*
    SlateX - 2026
*/
#include "PartRenderer.hpp"
#include "ShadowMapRenderer.hpp"
#include "../Debug.hpp"
#include "../../Engine/Math/Color3.hpp"
#include "../../Engine/FemkaDM/BasePart.hpp"
#include "../../Engine/FemkaDM/Lighting.hpp"
#include "../../Engine/FemkaDM/DataModel.hpp"
#include "../../Engine/FemkaDM/ShaderService.hpp"
#include "../../Engine/FemkaDM/RenderableRegistry.hpp"

#include <cmath>
#include <chrono>
#include <algorithm>
#include <iostream>

PartRenderer& PartRenderer::Get() {
    static PartRenderer Instance;
    return Instance;
}

void PartRenderer::Init() {
    if (m_initialized) return;

    m_meshOpaque.Init();
    m_meshTransparent.Init();

    // needed for Transparency to actually do anything — opaque batch
    // temporarily disables it, transparent batch re-enables it
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // box winding is CCW from outside (GL default), culling GL_BACK is
    // enough — same as before
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);

    m_initialized = true;
    std::cout << "[PartRenderer] Ready (instanced)\n";
}

// model = T * R * S, column-major, same as before
static void BuildModelMatrix(const CFrame& Cf, const Vector3& Scale, float* Out) {
    for (int Col = 0; Col < 3; Col++) {
        float ScaleComp = (Col == 0) ? Scale.X : (Col == 1 ? Scale.Y : Scale.Z);
        for (int Row = 0; Row < 3; Row++)
            Out[Col * 4 + Row] = Cf.R[Row * 3 + Col] * ScaleComp;
        Out[Col * 4 + 3] = 0.f;
    }
    Out[12] = Cf.Position.X;
    Out[13] = Cf.Position.Y;
    Out[14] = Cf.Position.Z;
    Out[15] = 1.f;
}

// Gribb-Hartmann frustum plane extraction from a column-major
// ViewProj (m[col*4+row]). Planes stored as (x,y,z,w) normalized, so
// dot(n,p) + w >= -radius means "sphere touches or inside". Costs 6
// sqrt per frame — nothing compared to what da culling saves
static void ExtractFrustumPlanes(const float* M, float Out[6][4]) {
    const float R[4][4] = {
        { M[0], M[4], M[ 8], M[12] },
        { M[1], M[5], M[ 9], M[13] },
        { M[2], M[6], M[10], M[14] },
        { M[3], M[7], M[11], M[15] },
    };
    // left = r3+r0, right = r3-r0, bottom = r3+r1, top = r3-r1,
    // near = r3+r2, far = r3-r2
    const int Sig[6][2] = { {1,0},{-1,0},{1,1},{-1,1},{1,2},{-1,2} };
    for (int i = 0; i < 6; i++) {
        float S = (float)Sig[i][0];
        int   Row = Sig[i][1];
        float X = R[3][0] + S * R[Row][0];
        float Y = R[3][1] + S * R[Row][1];
        float Z = R[3][2] + S * R[Row][2];
        float W = R[3][3] + S * R[Row][3];
        float Len = std::sqrt(X * X + Y * Y + Z * Z);
        if (Len > 1e-8f) { X /= Len; Y /= Len; Z /= Len; W /= Len; }
        Out[i][0] = X; Out[i][1] = Y; Out[i][2] = Z; Out[i][3] = W;
    }
}

// conservative sphere-vs-frustum: bounding sphere = half da Size
// diagonal, slightly over-inclusive on rotated thin parts — fine for
// culling, false positives only cost a rendered box
static bool SphereInFrustum(const float Planes[6][4], float X, float Y, float Z, float Rad) {
    for (int i = 0; i < 6; i++) {
        const float* P = Planes[i];
        if (P[0] * X + P[1] * Y + P[2] * Z + P[3] < -Rad) return false;
    }
    return true;
}

const PartRenderer::Uniforms& PartRenderer::GetUniforms(GLuint Prog) {
    auto It = m_uniformCache.find(Prog);
    if (It != m_uniformCache.end()) return It->second;

    Uniforms U;
    U.ViewProj        = glGetUniformLocation(Prog, "uViewProj");
    U.LightViewProj   = glGetUniformLocation(Prog, "uLightViewProj");
    U.LightDir        = glGetUniformLocation(Prog, "uLightDir");
    U.LightColor      = glGetUniformLocation(Prog, "uLightColor");
    U.Ambient         = glGetUniformLocation(Prog, "uAmbient");
    U.OutdoorAmbient  = glGetUniformLocation(Prog, "uOutdoorAmbient");
    U.Brightness      = glGetUniformLocation(Prog, "uBrightness");
    U.ShadowMap       = glGetUniformLocation(Prog, "uShadowMap");
    U.Time            = glGetUniformLocation(Prog, "uTime");
    U.ShadowDepthRange = glGetUniformLocation(Prog, "uShadowDepthRange");
    U.ShadowTexelWorld = glGetUniformLocation(Prog, "uShadowTexelWorld");
    U.ShadowMapCmp     = glGetUniformLocation(Prog, "uShadowMapCmp");
    // missing uniforms resolve to -1 and glUniform* ignores -1, so a
    // partial custom shader still works — same deal as before
    return m_uniformCache.emplace(Prog, U).first->second;
}

void PartRenderer::Render(const float* ViewProj4x4, float CamX, float CamY, float CamZ) {
    if (!m_initialized) Init();
    if (!m_initialized) return;

    auto ShaderSvc = DataModel::GetShaderService();
    GLuint Prog = ShaderSvc ? ShaderSvc->GetActiveProgram() : 0;
    if (!Prog) {
        static bool WarnedOnce = false;
        if (!WarnedOnce) {
            WarnedOnce = true;
            if (!ShaderSvc)
                std::cerr << "[PartRenderer] ShaderService not in DataModel — "
                             "add it to CreateDefaultServices, parts wont render\n";
            else
                std::cerr << "[PartRenderer] no active shader program "
                             "(default.glsl failed to compile) — parts wont render\n";
        }
        return;
    }

    glUseProgram(Prog);
    const Uniforms& U = GetUniforms(Prog);

    glUniformMatrix4fv(U.ViewProj, 1, GL_FALSE, ViewProj4x4);
    glUniformMatrix4fv(U.LightViewProj, 1, GL_FALSE, ShadowMapRenderer::Get().GetLightViewProj());

    static const auto StartTime = std::chrono::steady_clock::now();
    float TimeSec = std::chrono::duration<float>(std::chrono::steady_clock::now() - StartTime).count();
    glUniform1f(U.Time, TimeSec);

    auto LightingInst = DataModel::GetLighting();
    if (LightingInst) {
        Vector3 SunDir = LightingInst->GetSunDirection();
        Color3  Amb    = LightingInst->GetAmbient();
        Color3  OutAmb = LightingInst->GetOutdoorAmbient();
        glUniform3f(U.LightDir, SunDir.X, SunDir.Y, SunDir.Z);
        glUniform3f(U.LightColor, 1.f, 1.f, 1.f);
        glUniform3f(U.Ambient, Amb.R, Amb.G, Amb.B);
        // OutAmb.B here — was Amb.B before, copy-paste bug quietly
        // making da outdoor tint follow Ambient's blue channel
        glUniform3f(U.OutdoorAmbient, OutAmb.R, OutAmb.G, OutAmb.B);
        glUniform1f(U.Brightness, LightingInst->GetBrightness());
    } else {
        glUniform3f(U.LightDir, -0.5f, -1.0f, -0.3f);
        glUniform3f(U.LightColor, 1.f, 1.f, 1.f);
        glUniform3f(U.Ambient, 0.f, 0.f, 0.f);
        glUniform3f(U.OutdoorAmbient, 0.f, 0.f, 0.f);
        glUniform1f(U.Brightness, 1.f);
    }

    // texture unit 1 — unit 0 stays free for a future per-part diffuse
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, ShadowMapRenderer::Get().GetDepthTexture());
    glUniform1i(U.ShadowMap, 1);
    glUniform1f(U.ShadowDepthRange, ShadowMapRenderer::Get().GetDepthRange());
    glUniform1f(U.ShadowTexelWorld, ShadowMapRenderer::Get().GetTexelWorld());

    // unit 2 — same depth texture through da comparison sampler, for
    // hardware PCF via sampler2DShadow. Custom shaders dat dont declare
    // uShadowMapCmp get location -1 here, which glUniform1i ignores
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, ShadowMapRenderer::Get().GetDepthTexture());
    glBindSampler(2, ShadowMapRenderer::Get().GetCmpSampler());
    glUniform1i(U.ShadowMapCmp, 2);

    // ---- build instance lists: one registry pass, culled, split ----
    float Planes[6][4];
    ExtractFrustumPlanes(ViewProj4x4, Planes);

    m_opaqueList.clear();
    m_transList.clear();

    for (const auto& E : RenderableRegistry::Get().Of(RenderableType::Part)) {
        auto* Part = static_cast<BasePart*>(E.Obj);
        float Trans = Part->GetTransparency();
        float Fade = std::max(Trans, Part->GetLocalTransparencyModifier());
        if (Fade >= 1.f) continue; // invisible: skip entirely

        CFrame Cf = Part->GetCFrame();
        Vector3 Sz = Part->GetSize();

        float Rad = 0.5f * std::sqrt(Sz.X * Sz.X + Sz.Y * Sz.Y + Sz.Z * Sz.Z);
        if (!SphereInFrustum(Planes, Cf.Position.X, Cf.Position.Y, Cf.Position.Z, Rad))
            continue; // fully outside da view — da GPU was never gonna show it anyway

        PartInstance Inst;
        BuildModelMatrix(Cf, Sz, Inst.Model);
        Color3 Col = Part->GetColor();
        Inst.Color[0] = Col.R; Inst.Color[1] = Col.G; Inst.Color[2] = Col.B;
        Inst.Alpha = (1.f - Trans) * (1.f - Part->GetLocalTransparencyModifier());

        if (Fade > 0.f) {
            float Dx = Cf.Position.X - CamX;
            float Dy = Cf.Position.Y - CamY;
            float Dz = Cf.Position.Z - CamZ;
            m_transList.push_back({ Inst, Dx * Dx + Dy * Dy + Dz * Dz });
        } else {
            m_opaqueList.push_back(Inst);
        }
    }

    // ---- opaque batch: blend off, one draw ----
    glDisable(GL_BLEND);
    uint32_t N = m_meshOpaque.Upload(m_opaqueList.data(), (uint32_t)m_opaqueList.size());
    m_meshOpaque.Draw(N);
    uint32_t Drawn = N;

    // ---- transparent batch: sorted back-to-front, blend on ----
    // depth WRITE stays on: solid boxes, back-to-front order, keeps
    // interpenetrating boxes from double-blending. revisit if/when
    // non-convex transparent meshes show up
    std::sort(m_transList.begin(), m_transList.end(),
              [](const TransEntry& A, const TransEntry& B) { return A.Dist2 > B.Dist2; });
    m_transFlat.clear();
    m_transFlat.reserve(m_transList.size());
    for (const auto& T : m_transList) m_transFlat.push_back(T.Inst);

    glEnable(GL_BLEND);
    N = m_meshTransparent.Upload(m_transFlat.data(), (uint32_t)m_transFlat.size());
    m_meshTransparent.Draw(N);
    Drawn += N;

    Debug::Get().SetPartDraws(Drawn);
    glBindVertexArray(0);
    glUseProgram(0);
}

void PartRenderer::Shutdown() {
    m_meshOpaque.Shutdown();
    m_meshTransparent.Shutdown();
    m_uniformCache.clear();
    // da default program still belongs to ShaderService, untouched
    m_initialized = false;
    std::cout << "[PartRenderer] Shutdown\n";
}