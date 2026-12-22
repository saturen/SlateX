/*
    SlateX - 2026
*/
#pragma once
#include <GLES3/gl3.h>
#include <string>

// SkyRenderer — ported from gen2 (Client/Renderer/SkyRenderer.cpp).
// No actual sky mesh at all — just a full-screen "big triangle"
// ({-1,-1, 3,-1, -1,3} covers da whole viewport wif one triangle),
// rendered wif depth test disabled + depth write off, so real scene
// geometry drawn after it just naturally overwrites it everywhere
// except da background. Da shader reconstructs each pixel's view ray
// from uInvViewProj + camera position, den eider samples a real
// cubemap or converts da ray to equirectangular UV for a panorama —
// see Content/shaders/default.glsl's Sky Cubemap/Sky Sphere sections.
//
// Two modes, matching Sky.UsePanorama:
//   true  — ONE equirectangular texture (Sky.SkyPanoramaId)
//   false — 6 separate cube faces (Sky.SkyboxUp/Dn/Lf/Rt/Ft/Bk)
// If no Sky instance exists under Lighting at all, falls back to
// panorama mode wif da built-in slxcontent://Images/null_plainsky512.jpg
class SkyRenderer {
public:
    static SkyRenderer& Get();

    void Init();
    void Render(const float* ViewProj4x4, float CamX, float CamY, float CamZ);
    void Shutdown();

    bool IsReady() const { return m_initialized; }

private:
    SkyRenderer() = default;

    void BuildQuad();
    bool LoadFace(GLenum Target, const std::string& Ref);
    bool LoadCubemap(const std::string& Ft, const std::string& Bk,
                      const std::string& Lf, const std::string& Rt,
                      const std::string& Up, const std::string& Dn);
    bool LoadEquirect(const std::string& Ref);

    // what da currently-active Sky (or lack of one) resolves to
    struct ActiveSky {
        bool        UsePanorama = true;
        std::string PanoramaId  = "slxcontent://Images/Skies/kloppenheim_puresky.png";
        std::string Ft, Bk, Lf, Rt, Up, Dn;
    };
    ActiveSky ResolveActiveSky();
    void CheckSkyObject();

    void RenderCubemap(const float* InvVP, float Cx, float Cy, float Cz, float DayFactor);
    void RenderSphere(const float* ViewProj4x4, float Cx, float Cy, float Cz, float DayFactor);

    GLuint m_vao           = 0;
    GLuint m_vbo           = 0;
    GLuint m_cubemap       = 0;
    GLuint m_equirectTex   = 0;
    GLuint m_shaderCubemap = 0;
    GLuint m_shaderSphere  = 0;

    std::string m_curFt, m_curBk, m_curLf, m_curRt, m_curUp, m_curDn;
    std::string m_curSphereId;
    bool m_usingSphere = true;

    bool m_initialized = false;
};