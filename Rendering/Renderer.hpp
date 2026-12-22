/*
    SlateX - 2026
*/
#pragma once
#include "Slaves/ShadowMapRenderer.hpp"
#include <GLES3/gl3.h>

// Renderer — top level of da rendering pipeline. Spins up PartRenderer,
// computes view/proj every frame, drives Begin/RenderScene/End.
//
// Pulls da camera from DataModel::GetWorkspace()->GetCurrentCamera()
// (see Camera.hpp/Workspace.hpp), if one's assigned. If not — falls
// back to da manual eye/target from SetCamera() (see m_eyeX etc).
class Renderer {
public:
    static Renderer& Get();

    bool Init(int Width, int Height);
    void BeginFrame();
    void RenderScene();
    void EndFrame();
    void Shutdown();

    // call whenever da window's actual pixel size changes (see
    // SDLWindow's SDL_WINDOWEVENT_RESIZED handling) — updates da
    // aspect ratio used by BuildViewProj's Perspective() AND calls
    // glViewport itself. Without dis, resizing da window left da GL
    // viewport stuck at whatever size Init() saw first: da rendered
    // scene would just stay pinned to da old window corner/size while
    // da actual window grew/shrank around it, glViewport is what
    // actually tells GL "da framebuffer's drawable area is THIS now"
    void Resize(int Width, int Height);

    void SetCamera(float EyeX, float EyeY, float EyeZ,
                   float TargetX = 0, float TargetY = 0, float TargetZ = 0);

    // view-projection matrix the CURRENT frame renders with — read-only
    // access for the Workshop editor: picking + gizmo/selection-box
    // projection must use exactly what RenderScene drew with
    const float* GetViewProj() const { return m_viewProj; }

    // editor viewport: renders the scene into an offscreen FBO sized
    // (W,H) and returns its color texture, to be shown via ImGui::Image
    // in Workshop's docked Viewport window. The client path —
    // BeginFrame/RenderScene/EndFrame straight to the default
    // framebuffer — is untouched and still used by Client.
    GLuint GetViewportFrame(int W, int H);

    bool IsReady() const { return m_initialized; }

private:
    Renderer() = default;
    void BuildViewProj();

    // fallback when Workspace.CurrentCamera is unset — closer than da
    // old gen2 defaults (15,15,25), dose assumed bigger scenes than da
    // tiny test parts we're actually rendering right now
    float m_eyeX    =  5.f, m_eyeY    =  5.f, m_eyeZ    =  8.f;
    float m_targetX =  0.f, m_targetY =  0.f, m_targetZ =  0.f;
    float m_viewProj[16] = {};

    // whichever eye position ACTUALLY got used dis frame in
    // BuildViewProj — eider da real Camera's or da manual fallback
    // above. SkyRenderer needs da true camera position (to reconstruct
    // view rays correctly), not just da fallback ones
    float m_actualEyeX = 0.f, m_actualEyeY = 0.f, m_actualEyeZ = 0.f;

    // basis + fov of da camera actually used dis frame, da shadow
    // pass fits its ortho box to da slice of view frustum from dis
    ShadowCamera m_shadowCam{};

    int  m_width  = 1280;
    int  m_height = 720;
    bool m_initialized = false;

    // offscreen editor-viewport target, created lazily on size change
    // (see GetViewportFrame)
    GLuint m_vpFbo   = 0;
    GLuint m_vpTex   = 0;
    GLuint m_vpDepth = 0;
    int    m_vpW     = 0;
    int    m_vpH     = 0;
};