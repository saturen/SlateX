/*
    SlateX - 2026
*/
#pragma once
#include <GLES3/gl3.h>
#include <vector>
#include "PartInstances.hpp"

// camera description da shadow pass fits its box to — filled by
// Renderer::BuildViewProj every frame
struct ShadowCamera {
    float Eye[3]   = {};
    float Fwd[3]   = {};
    float Right[3] = {};
    float Up[3]    = {};
    float FovY     = 1.f;   // radians
    float Aspect   = 1.f;
};

// ShadowMapRenderer — depth-only pass from da sun's POV, instanced.
// Same two purposes as before: hard shadows + indoor/outdoor ambient
// selection. Da ortho box is fitted to da slice of da camera frustum
// (up to kShadowDist), and casters get culled against dat same box in
// light space — only casters dat can actually land a shadow in view
// get a matrix in da buffer
class ShadowMapRenderer {
public:
    static ShadowMapRenderer& Get();

    void Init();
    void Render(const ShadowCamera& Cam);
    void Shutdown();

    GLuint GetDepthTexture() const { return m_depthTex; }
    const float* GetLightViewProj() const { return m_lightViewProj; }

    // comparison sampler for hardware PCF — bind it on a second texture
    // unit next to da depth texture and read dat unit as sampler2DShadow.
    // m_depthTex itself keeps GL_NEAREST: custom shaders read it as a
    // plain sampler2D, and sampler state lives on da sampler object, not
    // da texture
    GLuint GetCmpSampler() const { return m_cmpSampler; }

    // da shader needs dese to turn its bias into WORLD units. depth range =
    // how many studs da 0..1 depth value spans, texel = studs per shadow texel
    float GetDepthRange() const { return m_depthRange; }
    float GetTexelWorld() const { return m_texelWorld; }

    bool IsReady() const { return m_initialized; }

private:
    ShadowMapRenderer() = default;

    static constexpr int   kMapSize    = 4096;
    static constexpr float kShadowDist = 60.f;  // how far from da camera shadows reach
    static constexpr float kPullback   = 150.f; // casters dis far toward da sun still count

    GLuint m_fbo      = 0;
    GLuint m_depthTex = 0;
    GLuint m_cmpSampler = 0;
    GLuint m_shader   = 0;
    GLint  m_locLightViewProj = -1; // cached at Init — dis program is
                                    // owned here, cant be hot-swapped
    float  m_lightView[16]     = {}; // kept separate: light-space culling needs it
    float  m_lightViewProj[16] = {};
    float  m_depthRange = 300.f;
    float  m_texelWorld = 0.15f;

    PartInstanceMesh m_mesh;
    std::vector<PartInstance> m_instances;

    bool m_initialized = false;
};