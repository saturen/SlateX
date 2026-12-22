/*
    SlateX - 2026
*/
#include "Renderer.hpp"
#include "Debug.hpp"
#include "Slaves/PartRenderer.hpp"
#include "Slaves/SkyRenderer.hpp"
#include "Slaves/ShadowMapRenderer.hpp"
#include "Slaves/DecalRenderer.hpp"
#include "TextureCache.hpp"
#include "../Engine/FemkaDM/DataModel.hpp"
#include "../Engine/FemkaDM/Workspace.hpp"
#include "../Engine/FemkaDM/Camera.hpp"
#include <GLES3/gl3.h>
#include <iostream>
#include <cmath>
#include <cstring>

Renderer& Renderer::Get() {
    static Renderer Instance;
    return Instance;
}

static void MatMul(const float* A, const float* B, float* Out) {
    for (int Col = 0; Col < 4; Col++)
        for (int Row = 0; Row < 4; Row++) {
            Out[Col*4+Row] = 0;
            for (int K = 0; K < 4; K++)
                Out[Col*4+Row] += A[K*4+Row] * B[Col*4+K];
        }
}

static void Perspective(float FovY, float Aspect,
                         float ZNear, float ZFar, float* Out) {
    memset(Out, 0, 64);
    float F = 1.0f / std::tan(FovY * 0.5f);
    Out[0]  = F / Aspect;
    Out[5]  = F;
    Out[10] = (ZFar + ZNear) / (ZNear - ZFar);
    Out[11] = -1.f;
    Out[14] = (2.f * ZFar * ZNear) / (ZNear - ZFar);
}

static void LookAt(float Ex, float Ey, float Ez,
                    float Cx, float Cy, float Cz,
                    float Ux, float Uy, float Uz,
                    float* Out) {
    float Fx = Cx-Ex, Fy = Cy-Ey, Fz = Cz-Ez;
    float Fl = std::sqrt(Fx*Fx+Fy*Fy+Fz*Fz);
    if (Fl < 1e-6f) { Fx=0; Fy=0; Fz=-1; } else { Fx/=Fl; Fy/=Fl; Fz/=Fl; }

    // right = forward x up
    float Rx = Fy*Uz - Fz*Uy;
    float Ry = Fz*Ux - Fx*Uz;
    float Rz = Fx*Uy - Fy*Ux;
    float Rl = std::sqrt(Rx*Rx+Ry*Ry+Rz*Rz);
    if (Rl < 1e-6f) { Rx=1; Ry=0; Rz=0; } else { Rx/=Rl; Ry/=Rl; Rz/=Rl; }

    // up2 = right x forward
    float Upx = Ry*Fz - Rz*Fy;
    float Upy = Rz*Fx - Rx*Fz;
    float Upz = Rx*Fy - Ry*Fx;

    memset(Out, 0, 64);
    Out[0]=Rx;  Out[1]=Upx; Out[2]=-Fx;
    Out[4]=Ry;  Out[5]=Upy; Out[6]=-Fy;
    Out[8]=Rz;  Out[9]=Upz; Out[10]=-Fz;
    Out[12]=-(Rx*Ex+Ry*Ey+Rz*Ez);
    Out[13]=-(Upx*Ex+Upy*Ey+Upz*Ez);
    Out[14]= (Fx*Ex+Fy*Ey+Fz*Ez);
    Out[15]=1.f;
}

bool Renderer::Init(int Width, int Height) {
    m_width  = Width;
    m_height = Height;
    glViewport(0, 0, Width, Height); // GL contexts usually default to dis anyway, but explicit > implicit

    glClearColor(0.15f, 0.15f, 0.18f, 1.0f);
    glEnable(GL_DEPTH_TEST);

    const GLubyte* ver = glGetString(GL_VERSION);
    if (ver) {
        std::cout << "[Renderer] GLES " << ver << "\n";
    }
    else {
        // if dis fires: check SDL_GL_GetCurrentContext(), SDL_GetError()
        // and glGetError()
        std::cerr << "[Renderer] glGetString(GL_VERSION) == NULL\n";
    }

    m_initialized = true;

    PartRenderer::Get().Init();
    SkyRenderer::Get().Init();
    ShadowMapRenderer::Get().Init();
    DecalRenderer::Get().Init();
    BuildViewProj();
    return true;
}

void Renderer::BuildViewProj() {
    float View[16], Proj[16];
    float Aspect = (m_height > 0) ? (float)m_width / (float)m_height : 16.f/9.f;

    auto Ws  = DataModel::GetWorkspace();
    auto Cam = Ws ? Ws->GetCamera() : nullptr;

    if (Cam) {
        CFrame Cf       = Cam->GetCFrame();
        Vector3 Eye     = Cf.Position;
        Vector3 LookDir = Cf.LookVector();
        Vector3 Up      = Cf.UpVector();
        Vector3 Right   = Cf.RightVector();
        Vector3 Target  = Eye + LookDir;
        float   FovY    = Cam->GetFieldOfView() * 3.14159265f / 180.f;

        m_actualEyeX = Eye.X; m_actualEyeY = Eye.Y; m_actualEyeZ = Eye.Z;

        LookAt(Eye.X, Eye.Y, Eye.Z, Target.X, Target.Y, Target.Z, Up.X, Up.Y, Up.Z, View);
        Perspective(FovY, Aspect, 0.1f, 2000.f, Proj);

        m_shadowCam.Eye[0]   = Eye.X;     m_shadowCam.Eye[1]   = Eye.Y;     m_shadowCam.Eye[2]   = Eye.Z;
        m_shadowCam.Fwd[0]   = LookDir.X; m_shadowCam.Fwd[1]   = LookDir.Y; m_shadowCam.Fwd[2]   = LookDir.Z;
        m_shadowCam.Right[0] = Right.X;   m_shadowCam.Right[1] = Right.Y;   m_shadowCam.Right[2] = Right.Z;
        m_shadowCam.Up[0]    = Up.X;      m_shadowCam.Up[1]    = Up.Y;      m_shadowCam.Up[2]    = Up.Z;
        m_shadowCam.FovY     = FovY;
        m_shadowCam.Aspect   = Aspect;
    } else {
        // no Camera assigned to Workspace.CurrentCamera yet — fall back
        // to da manual eye/target from SetCamera, same as before
        m_actualEyeX = m_eyeX; m_actualEyeY = m_eyeY; m_actualEyeZ = m_eyeZ;

        LookAt(m_eyeX, m_eyeY, m_eyeZ, m_targetX, m_targetY, m_targetZ, 0, 1, 0, View);
        float FovY = 60.f * 3.14159265f / 180.f;
        Perspective(FovY, Aspect, 0.1f, 2000.f, Proj);

        // shadow camera basis from eye/target, world-up (0,1,0)
        float F[3] = { m_targetX - m_eyeX, m_targetY - m_eyeY, m_targetZ - m_eyeZ };
        float Fl = std::sqrt(F[0]*F[0] + F[1]*F[1] + F[2]*F[2]);
        if (Fl < 1e-6f) { F[0] = 0.f; F[1] = 0.f; F[2] = -1.f; Fl = 1.f; }
        for (int i = 0; i < 3; i++) F[i] /= Fl;

        float R[3] = { -F[2], 0.f, F[0] };
        float Rl = std::sqrt(R[0]*R[0] + R[2]*R[2]);
        if (Rl < 1e-6f) { R[0] = 1.f; R[1] = 0.f; R[2] = 0.f; } else { R[0] /= Rl; R[2] /= Rl; }

        float U[3] = {
            R[1]*F[2] - R[2]*F[1],
            R[2]*F[0] - R[0]*F[2],
            R[0]*F[1] - R[1]*F[0],
        };

        for (int i = 0; i < 3; i++) {
            m_shadowCam.Eye[i]   = (i == 0) ? m_eyeX : (i == 1 ? m_eyeY : m_eyeZ);
            m_shadowCam.Fwd[i]   = F[i];
            m_shadowCam.Right[i] = R[i];
            m_shadowCam.Up[i]    = U[i];
        }
        m_shadowCam.FovY   = FovY;
        m_shadowCam.Aspect = Aspect;
    }

    MatMul(Proj, View, m_viewProj);
}

void Renderer::Resize(int Width, int Height) {
    if (Width <= 0 || Height <= 0) return; // minimized window etc — SDL can report 0, dont divide by it later
    m_width  = Width;
    m_height = Height;
    glViewport(0, 0, Width, Height);
}

void Renderer::SetCamera(float Ex, float Ey, float Ez,
                          float Tx, float Ty, float Tz) {
    m_eyeX=Ex; m_eyeY=Ey; m_eyeZ=Ez;
    m_targetX=Tx; m_targetY=Ty; m_targetZ=Tz;
}

void Renderer::BeginFrame() {
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void Renderer::RenderScene() {
    BuildViewProj();

    // depth-only pass from da sun's viewpoint FIRST — PartRenderer's
    // own main pass needs to SAMPLE da finished shadow map, so dis has
    // to fully complete before it. Changes glViewport to da shadow
    // map's own size internally — has to be restored to da real
    // window size right after, or everyting else dis frame would draw
    // into da wrong corner/scale
    {
        DebugScope Scope(DebugPass::Shadow);
        ShadowMapRenderer::Get().Render(m_shadowCam);
    }
    glViewport(0, 0, m_width, m_height);

    {
        DebugScope Scope(DebugPass::Sky);
        SkyRenderer::Get().Render(m_viewProj, m_actualEyeX, m_actualEyeY, m_actualEyeZ);
    }
    {
        DebugScope Scope(DebugPass::Parts);
        PartRenderer::Get().Render(m_viewProj, m_actualEyeX, m_actualEyeY, m_actualEyeZ);
        DecalRenderer::Get().Render(m_viewProj);
    }
}

void Renderer::EndFrame() {}

// editor viewport: scene into an offscreen FBO at the panel's size.
// BuildViewProj reads m_width/m_height for the aspect, so they're
// borrowed for the viewport dims and restored after. The shadow pass
// finishes with framebuffer 0 bound (same as RenderScene's window
// path), so the FBO gets rebound before sky/parts — without that, the
// scene would leak onto the window behind the panels.
GLuint Renderer::GetViewportFrame(int W, int H) {
    if (!m_initialized || W < 8 || H < 8) return 0;

    if (m_vpW != W || m_vpH != H) {
        if (m_vpTex)   { glDeleteTextures(1, &m_vpTex);         m_vpTex = 0; }
        if (m_vpDepth) { glDeleteRenderbuffers(1, &m_vpDepth);  m_vpDepth = 0; }
        if (m_vpFbo)   { glDeleteFramebuffers(1, &m_vpFbo);     m_vpFbo = 0; }

        glGenTextures(1, &m_vpTex);
        glBindTexture(GL_TEXTURE_2D, m_vpTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        glGenRenderbuffers(1, &m_vpDepth);
        glBindRenderbuffer(GL_RENDERBUFFER, m_vpDepth);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, W, H);

        glGenFramebuffers(1, &m_vpFbo);
        glBindFramebuffer(GL_FRAMEBUFFER, m_vpFbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_vpTex, 0);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, m_vpDepth);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);

        m_vpW = W;
        m_vpH = H;
    }

    glBindFramebuffer(GL_FRAMEBUFFER, m_vpFbo);
    glViewport(0, 0, W, H);
    glClearColor(0.15f, 0.15f, 0.18f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    int SaveW = m_width, SaveH = m_height;
    m_width = W;
    m_height = H;
    BuildViewProj();

    ShadowMapRenderer::Get().Render(m_shadowCam);
    glBindFramebuffer(GL_FRAMEBUFFER, m_vpFbo);
    glViewport(0, 0, W, H);
    SkyRenderer::Get().Render(m_viewProj, m_actualEyeX, m_actualEyeY, m_actualEyeZ);
    PartRenderer::Get().Render(m_viewProj, m_actualEyeX, m_actualEyeY, m_actualEyeZ);
    DecalRenderer::Get().Render(m_viewProj);

    m_width = SaveW;
    m_height = SaveH;

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, m_width, m_height);
    return m_vpTex;
}

void Renderer::Shutdown() {
    if (m_vpFbo)   { glDeleteFramebuffers(1, &m_vpFbo);    m_vpFbo = 0; }
    if (m_vpTex)   { glDeleteTextures(1, &m_vpTex);        m_vpTex = 0; }
    if (m_vpDepth) { glDeleteRenderbuffers(1, &m_vpDepth); m_vpDepth = 0; }

    PartRenderer::Get().Shutdown();
    SkyRenderer::Get().Shutdown();
    ShadowMapRenderer::Get().Shutdown();
    DecalRenderer::Get().Shutdown();
    TextureCache::Get().Shutdown();
    m_initialized = false;
    std::cout << "[Renderer] Shutdown\n";
}