/*
    SlateX - 2026
*/
#pragma once
#include <vector>
#include <GLES3/gl3.h>

// DecalRenderer — draws Decals + Shirt/Pants as blended overlay quads
// floating 0.02 studs off da parent part's faces, one program, one
// stream, texture-grouped runs. Runs right after PartRenderer in both
// da window and workshop-FBO paths
class DecalRenderer {
public:
    static DecalRenderer& Get();

    void Init();
    void Shutdown();
    void Render(const float* ViewProj4x4);

private:
    DecalRenderer() = default;

    struct Uniforms {
        GLint ViewProj        = -1;
        GLint LightViewProj   = -1;
        GLint LightDir        = -1;
        GLint LightColor      = -1;
        GLint Ambient         = -1;
        GLint OutdoorAmbient  = -1;
        GLint Brightness      = -1;
        GLint ShadowMap       = -1;
        GLint ShadowMapCmp    = -1;
        GLint ShadowDepthRange= -1;
        GLint ShadowTexelWorld= -1;
        GLint Tex             = -1;
    };

    struct Run { GLuint Tex; GLint First; GLsizei Count; };

    bool m_initialized = false;
    GLuint m_program = 0;
    GLuint m_vao = 0;
    GLuint m_vbo = 0;
    Uniforms m_u;
    std::vector<float> m_stream;
    std::vector<Run> m_runs;
};
