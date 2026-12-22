/*
    SlateX - 2026
*/
#include "ShadowMapRenderer.hpp"
#include "Compiler/ShaderCompiler.hpp"
#include "../../Engine/FemkaDM/DataModel.hpp"
#include "../../Engine/FemkaDM/Lighting.hpp"
#include "../../Engine/FemkaDM/BasePart.hpp"
#include "../../Engine/FemkaDM/RenderableRegistry.hpp"
#include "../Debug.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>

static void MatMul(const float* A, const float* B, float* Out) {
    for (int Col = 0; Col < 4; Col++)
        for (int Row = 0; Row < 4; Row++) {
            Out[Col*4+Row] = 0;
            for (int K = 0; K < 4; K++)
                Out[Col*4+Row] += A[K*4+Row] * B[Col*4+K];
        }
}

static void Ortho(float Left, float Right, float Bottom, float Top, float Near, float Far, float* Out) {
    std::memset(Out, 0, 64);
    Out[0]  = 2.f / (Right - Left);
    Out[5]  = 2.f / (Top - Bottom);
    Out[10] = -2.f / (Far - Near);
    Out[12] = -(Right + Left) / (Right - Left);
    Out[13] = -(Top + Bottom) / (Top - Bottom);
    Out[14] = -(Far + Near) / (Far - Near);
    Out[15] = 1.f;
}

static void LookAt(float Ex, float Ey, float Ez, float Cx, float Cy, float Cz,
                    float Ux, float Uy, float Uz, float* Out) {
    float Fx = Cx-Ex, Fy = Cy-Ey, Fz = Cz-Ez;
    float Fl = std::sqrt(Fx*Fx+Fy*Fy+Fz*Fz);
    if (Fl < 1e-6f) { Fx=0; Fy=0; Fz=-1; } else { Fx/=Fl; Fy/=Fl; Fz/=Fl; }

    float Rx = Fy*Uz - Fz*Uy;
    float Ry = Fz*Ux - Fx*Uz;
    float Rz = Fx*Uy - Fy*Ux;
    float Rl = std::sqrt(Rx*Rx+Ry*Ry+Rz*Rz);
    if (Rl < 1e-6f) {
        // sun straight up/down, forward parallel to our up guess —
        // switch up axis so right/up dont collapse to zero
        Ux = 1.f; Uy = 0.f; Uz = 0.f;
        Rx = Fy*Uz - Fz*Uy; Ry = Fz*Ux - Fx*Uz; Rz = Fx*Uy - Fy*Ux;
        Rl = std::sqrt(Rx*Rx+Ry*Ry+Rz*Rz);
    }
    Rx/=Rl; Ry/=Rl; Rz/=Rl;

    float Upx = Ry*Fz - Rz*Fy;
    float Upy = Rz*Fx - Rx*Fz;
    float Upz = Rx*Fy - Ry*Fx;

    std::memset(Out, 0, 64);
    Out[0]=Rx;  Out[1]=Upx; Out[2]=-Fx;
    Out[4]=Ry;  Out[5]=Upy; Out[6]=-Fy;
    Out[8]=Rz;  Out[9]=Upz; Out[10]=-Fz;
    Out[12]=-(Rx*Ex+Ry*Ey+Rz*Ez);
    Out[13]=-(Upx*Ex+Upy*Ey+Upz*Ez);
    Out[14]= (Fx*Ex+Fy*Ey+Fz*Ez);
    Out[15]=1.f;
}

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

ShadowMapRenderer& ShadowMapRenderer::Get() {
    static ShadowMapRenderer Instance;
    return Instance;
}

void ShadowMapRenderer::Init() {
    if (m_initialized) return;

    m_shader = ShaderCompiler::CompileNamed("Content/shaders/default.glsl", "vertex_depth", "fragment_depth");
    if (!m_shader) {
        std::cerr << "[ShadowMapRenderer] Failed to load depth shader\n";
        return;
    }
    m_locLightViewProj = glGetUniformLocation(m_shader, "uLightViewProj");

    glGenTextures(1, &m_depthTex);
    glBindTexture(GL_TEXTURE_2D, m_depthTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, kMapSize, kMapSize,
                 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);

    // hardware PCF: GL_LINEAR + COMPARE_REF_TO_TEXTURE makes a shadow-map
    // sample on dis sampler return da bilinear-weighted fraction of its
    // 2x2 footprint passing da depth test. Lives on da sampler object, so
    // m_depthTex's own NEAREST state (dat custom shaders rely on) is
    // untouched. LEQUAL matches da old `Ref <= Depth` test exactly
    glGenSamplers(1, &m_cmpSampler);
    glSamplerParameteri(m_cmpSampler, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glSamplerParameteri(m_cmpSampler, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glSamplerParameteri(m_cmpSampler, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glSamplerParameteri(m_cmpSampler, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glSamplerParameteri(m_cmpSampler, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glSamplerParameteri(m_cmpSampler, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);

    glGenFramebuffers(1, &m_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, m_depthTex, 0);
    GLenum DrawBuffers[1] = { GL_NONE };
    glDrawBuffers(1, DrawBuffers);
    glReadBuffer(GL_NONE);

    GLenum Status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (Status != GL_FRAMEBUFFER_COMPLETE) {
        std::cerr << "[ShadowMapRenderer] FBO incomplete, status=" << Status << "\n";
        return;
    }

    m_mesh.Init();
    m_initialized = true;
    std::cout << "[ShadowMapRenderer] Ready (" << kMapSize << "x" << kMapSize << ", instanced, fitted)\n";
}

void ShadowMapRenderer::Shutdown() {
    m_mesh.Shutdown();
    if (m_fbo)        glDeleteFramebuffers(1, &m_fbo);
    if (m_depthTex)   glDeleteTextures(1, &m_depthTex);
    if (m_cmpSampler) glDeleteSamplers(1, &m_cmpSampler);
    if (m_shader)     glDeleteProgram(m_shader);
    m_fbo = m_depthTex = m_cmpSampler = m_shader = 0;
    m_initialized = false;
    std::cout << "[ShadowMapRenderer] Shutdown\n";
}

void ShadowMapRenderer::Render(const ShadowCamera& Cam) {
    if (!m_initialized) return;

    auto LightingInst = DataModel::GetLighting();
    Vector3 Sun = LightingInst ? LightingInst->GetSunDirection() : Vector3(0.3f, -0.8f, 0.2f);

    // 8 corners of da camera frustum, cut off at kShadowDist
    const float TanY = std::tan(Cam.FovY * 0.5f);
    const float TanX = TanY * Cam.Aspect;
    const float Dist[2] = { 0.1f, kShadowDist };

    float Corners[8][3];
    int n = 0;
    for (int d = 0; d < 2; d++)
        for (int sy = -1; sy <= 1; sy += 2)
            for (int sx = -1; sx <= 1; sx += 2) {
                float D = Dist[d];
                for (int k = 0; k < 3; k++)
                    Corners[n][k] = Cam.Eye[k] + Cam.Fwd[k] * D
                                  + Cam.Right[k] * (sx * TanX * D)
                                  + Cam.Up[k]    * (sy * TanY * D);
                n++;
            }

    // light view anchored at da WORLD ORIGIN (not at da camera), so light
    // X/Y of a world point never changes when da camera moves — dat's
    // what makes texel snapping below actually stop shadow shimmer
    LookAt(0.f, 0.f, 0.f, Sun.X, Sun.Y, Sun.Z, 0.f, 1.f, 0.f, m_lightView);

    float MinX =  1e30f, MaxX = -1e30f;
    float MinY =  1e30f, MaxY = -1e30f;
    float MinZ =  1e30f, MaxZ = -1e30f;
    for (int i = 0; i < 8; i++) {
        float X = Corners[i][0], Y = Corners[i][1], Z = Corners[i][2];
        float Lx = m_lightView[0]*X + m_lightView[4]*Y + m_lightView[ 8]*Z;
        float Ly = m_lightView[1]*X + m_lightView[5]*Y + m_lightView[ 9]*Z;
        float Lz = m_lightView[2]*X + m_lightView[6]*Y + m_lightView[10]*Z;
        MinX = std::min(MinX, Lx); MaxX = std::max(MaxX, Lx);
        MinY = std::min(MinY, Ly); MaxY = std::max(MaxY, Ly);
        MinZ = std::min(MinZ, Lz); MaxZ = std::max(MaxZ, Lz);
    }

    // size rounds UP (plus one extra step of padding, snapping da min
    // corner down can eat up to a texel at da far edge) so it doesnt
    // breathe every frame, den da min corner snaps to da texel grid.
    // Not perfect — size still jumps when da step changes — but kills
    // da constant crawling
    const float Step = 4.f;
    float W = (std::ceil((MaxX - MinX) / Step) + 1.f) * Step;
    float H = (std::ceil((MaxY - MinY) / Step) + 1.f) * Step;
    float TexelX = W / kMapSize, TexelY = H / kMapSize;
    MinX = std::floor(MinX / TexelX) * TexelX;  MaxX = MinX + W;
    MinY = std::floor(MinY / TexelY) * TexelY;  MaxY = MinY + H;

    // view looks down -Z: bigger Lz = closer to da sun. near plane gets
    // pulled back toward da sun so casters outside da camera's view
    // (but between it and da sun) still land in da map
    float Near = -(MaxZ + kPullback);
    float Far  = -MinZ;
    m_depthRange = Far - Near;
    m_texelWorld = std::max(TexelX, TexelY);

    float Proj[16];
    Ortho(MinX, MaxX, MinY, MaxY, Near, Far, Proj);
    MatMul(Proj, m_lightView, m_lightViewProj);

    // ---- cull against da SAME box, one registry pass ----
    m_instances.clear();
    for (const auto& E : RenderableRegistry::Get().Of(RenderableType::Part)) {
        auto* Part = static_cast<BasePart*>(E.Obj);
        if (Part->GetTransparency() >= 1.f) continue;
        if (!Part->GetCastShadow()) continue;

        CFrame Cf = Part->GetCFrame();
        Vector3 Sz = Part->GetSize();
        float Rad = 0.5f * std::sqrt(Sz.X * Sz.X + Sz.Y * Sz.Y + Sz.Z * Sz.Z);

        float X = Cf.Position.X, Y = Cf.Position.Y, Z = Cf.Position.Z;
        float Lx = m_lightView[0]*X + m_lightView[4]*Y + m_lightView[ 8]*Z;
        float Ly = m_lightView[1]*X + m_lightView[5]*Y + m_lightView[ 9]*Z;
        float Lz = m_lightView[2]*X + m_lightView[6]*Y + m_lightView[10]*Z;

        if (Lx < MinX - Rad || Lx > MaxX + Rad) continue;
        if (Ly < MinY - Rad || Ly > MaxY + Rad) continue;
        float Depth = -Lz;
        if (Depth < Near - Rad || Depth > Far + Rad) continue;

        PartInstance Inst;
        std::memset(&Inst, 0, sizeof(Inst)); // color/alpha unused by da depth shader
        BuildModelMatrix(Cf, Sz, Inst.Model);
        m_instances.push_back(Inst);
    }

    glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
    glViewport(0, 0, kMapSize, kMapSize);
    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);

    glUseProgram(m_shader);
    glUniformMatrix4fv(m_locLightViewProj, 1, GL_FALSE, m_lightViewProj);

    uint32_t N = m_mesh.Upload(m_instances.data(), (uint32_t)m_instances.size());
    m_mesh.Draw(N);
    Debug::Get().SetShadowDraws(N);

    glBindVertexArray(0);
    glUseProgram(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    // caller restores da real viewport — same contract as before
}