/*
    SlateX - 2026
*/
#include "SkyRenderer.hpp"
#include "Compiler/ShaderCompiler.hpp"
#include "../../Engine/FemkaDM/DataModel.hpp"
#include "../../Engine/FemkaDM/Lighting.hpp"
#include "../../Engine/FemkaDM/Sky.hpp"
#include "../../Engine/JoinScript/ContentResolver.hpp"

// implementation lives in TextureCache.cpp (single STB owner) — include is declarations only
#include "../Vendor/stb_image.h"

#include <iostream>
#include <cmath>
#include <cstring>

// generic 4x4 inverse, no engine-specific deps — ported verbatim from
// gen2, needed to turn ViewProj back into "where does dis screen pixel
// actually point in world space" for da sky shaders
static bool Mat4Inverse(const float* M, float* Out) {
    float Inv[16];
    Inv[0]  =  M[5]*M[10]*M[15]-M[5]*M[11]*M[14]-M[9]*M[6]*M[15]+M[9]*M[7]*M[14]+M[13]*M[6]*M[11]-M[13]*M[7]*M[10];
    Inv[4]  = -M[4]*M[10]*M[15]+M[4]*M[11]*M[14]+M[8]*M[6]*M[15]-M[8]*M[7]*M[14]-M[12]*M[6]*M[11]+M[12]*M[7]*M[10];
    Inv[8]  =  M[4]*M[9]*M[15] -M[4]*M[11]*M[13]-M[8]*M[5]*M[15]+M[8]*M[7]*M[13]+M[12]*M[5]*M[11]-M[12]*M[7]*M[9];
    Inv[12] = -M[4]*M[9]*M[14] +M[4]*M[10]*M[13]+M[8]*M[5]*M[14]-M[8]*M[6]*M[13]-M[12]*M[5]*M[10]+M[12]*M[6]*M[9];
    Inv[1]  = -M[1]*M[10]*M[15]+M[1]*M[11]*M[14]+M[9]*M[2]*M[15]-M[9]*M[3]*M[14]-M[13]*M[2]*M[11]+M[13]*M[3]*M[10];
    Inv[5]  =  M[0]*M[10]*M[15]-M[0]*M[11]*M[14]-M[8]*M[2]*M[15]+M[8]*M[3]*M[14]+M[12]*M[2]*M[11]-M[12]*M[3]*M[10];
    Inv[9]  = -M[0]*M[9]*M[15] +M[0]*M[11]*M[13]+M[8]*M[1]*M[15]-M[8]*M[3]*M[13]-M[12]*M[1]*M[11]+M[12]*M[3]*M[9];
    Inv[13] =  M[0]*M[9]*M[14] -M[0]*M[10]*M[13]-M[8]*M[1]*M[14]+M[8]*M[2]*M[13]+M[12]*M[1]*M[10]-M[12]*M[2]*M[9];
    Inv[2]  =  M[1]*M[6]*M[15] -M[1]*M[7]*M[14] -M[5]*M[2]*M[15]+M[5]*M[3]*M[14]+M[13]*M[2]*M[7] -M[13]*M[3]*M[6];
    Inv[6]  = -M[0]*M[6]*M[15] +M[0]*M[7]*M[14] +M[4]*M[2]*M[15]-M[4]*M[3]*M[14]-M[12]*M[2]*M[7] +M[12]*M[3]*M[6];
    Inv[10] =  M[0]*M[5]*M[15] -M[0]*M[7]*M[13] -M[4]*M[1]*M[15]+M[4]*M[3]*M[13]+M[12]*M[1]*M[7] -M[12]*M[3]*M[5];
    Inv[14] = -M[0]*M[5]*M[14] +M[0]*M[6]*M[13] +M[4]*M[1]*M[14]-M[4]*M[2]*M[13]-M[12]*M[1]*M[6] +M[12]*M[2]*M[5];
    Inv[3]  = -M[1]*M[6]*M[11] +M[1]*M[7]*M[10] +M[5]*M[2]*M[11]-M[5]*M[3]*M[10]-M[9]*M[2]*M[7]  +M[9]*M[3]*M[6];
    Inv[7]  =  M[0]*M[6]*M[11] -M[0]*M[7]*M[10] -M[4]*M[2]*M[11]+M[4]*M[3]*M[10]+M[8]*M[2]*M[7]  -M[8]*M[3]*M[6];
    Inv[11] = -M[0]*M[5]*M[11] +M[0]*M[7]*M[9]  +M[4]*M[1]*M[11]-M[4]*M[3]*M[9] -M[8]*M[1]*M[7]  +M[8]*M[3]*M[5];
    Inv[15] =  M[0]*M[5]*M[10] -M[0]*M[6]*M[9]  -M[4]*M[1]*M[10]+M[4]*M[2]*M[9] +M[8]*M[1]*M[6]  -M[8]*M[2]*M[5];
    float Det = M[0]*Inv[0]+M[1]*Inv[4]+M[2]*Inv[8]+M[3]*Inv[12];
    if (std::fabs(Det) < 1e-8f) return false;
    float Id = 1.0f / Det;
    for (int i = 0; i < 16; i++) Out[i] = Inv[i] * Id;
    return true;
}

SkyRenderer& SkyRenderer::Get() {
    static SkyRenderer Instance;
    return Instance;
}

void SkyRenderer::Init() {
    if (m_initialized) return;

    std::string ShaderPath = "Content/shaders/default.glsl";
    m_shaderCubemap = ShaderCompiler::CompileNamed(ShaderPath, "vertex_sky_cubemap", "fragment_sky_cubemap");
    m_shaderSphere  = ShaderCompiler::CompileNamed(ShaderPath, "vertex_sky_sphere",  "fragment_sky_sphere");

    if (!m_shaderCubemap || !m_shaderSphere) {
        std::cerr << "[SkyRenderer] Failed to load sky shaders\n";
        return;
    }

    BuildQuad();
    m_initialized = true;
    std::cout << "[SkyRenderer] Ready\n";
    // texture itself loads lazily on da first Render() call, via CheckSkyObject()
}

void SkyRenderer::Shutdown() {
    if (m_vao)         glDeleteVertexArrays(1, &m_vao);
    if (m_vbo)         glDeleteBuffers(1,     &m_vbo);
    if (m_cubemap)     glDeleteTextures(1,    &m_cubemap);
    if (m_equirectTex) glDeleteTextures(1,    &m_equirectTex);

    m_vao = m_vbo = m_cubemap = m_equirectTex = 0;
    m_shaderCubemap = m_shaderSphere = 0;
    m_curFt = m_curBk = m_curLf = m_curRt = m_curUp = m_curDn = "";
    m_curSphereId = "";
    m_initialized = false;
    std::cout << "[SkyRenderer] Shutdown\n";
}

void SkyRenderer::BuildQuad() {
    float Verts[] = { -1.f,-1.f,  3.f,-1.f,  -1.f,3.f };
    glGenVertexArrays(1, &m_vao);
    glGenBuffers(1, &m_vbo);
    glBindVertexArray(m_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(Verts), Verts, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
    glBindVertexArray(0);
}

bool SkyRenderer::LoadFace(GLenum Target, const std::string& Ref) {
    auto Data = ContentResolver::Resolve(Ref);
    if (!Data || Data->empty()) {
        std::cerr << "[SkyRenderer] Missing face: " << Ref << "\n";
        return false;
    }

    int W, H, Ch;
    uint8_t* Pixels = stbi_load_from_memory(Data->data(), static_cast<int>(Data->size()), &W, &H, &Ch, 3);
    if (!Pixels) {
        std::cerr << "[SkyRenderer] stbi failed (" << Ref << "): " << stbi_failure_reason() << "\n";
        return false;
    }
    glTexImage2D(Target, 0, GL_RGB, W, H, 0, GL_RGB, GL_UNSIGNED_BYTE, Pixels);
    stbi_image_free(Pixels);
    return true;
}

bool SkyRenderer::LoadCubemap(const std::string& Ft, const std::string& Bk,
                                const std::string& Lf, const std::string& Rt,
                                const std::string& Up, const std::string& Dn) {
    if (m_cubemap) glDeleteTextures(1, &m_cubemap);
    glGenTextures(1, &m_cubemap);
    glBindTexture(GL_TEXTURE_CUBE_MAP, m_cubemap);

    bool Ok = true;
    Ok &= LoadFace(GL_TEXTURE_CUBE_MAP_POSITIVE_X, Rt);
    Ok &= LoadFace(GL_TEXTURE_CUBE_MAP_NEGATIVE_X, Lf);
    Ok &= LoadFace(GL_TEXTURE_CUBE_MAP_POSITIVE_Y, Up);
    Ok &= LoadFace(GL_TEXTURE_CUBE_MAP_NEGATIVE_Y, Dn);
    Ok &= LoadFace(GL_TEXTURE_CUBE_MAP_POSITIVE_Z, Bk);
    Ok &= LoadFace(GL_TEXTURE_CUBE_MAP_NEGATIVE_Z, Ft);

    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);

    if (Ok) {
        m_curFt=Ft; m_curBk=Bk; m_curLf=Lf; m_curRt=Rt; m_curUp=Up; m_curDn=Dn;
        std::cout << "[SkyRenderer] Cubemap loaded\n";
    }
    return Ok;
}

bool SkyRenderer::LoadEquirect(const std::string& Ref) {
    if (Ref == m_curSphereId && m_equirectTex) return true; // already da active texture, skip re-decoding it every frame

    auto Data = ContentResolver::Resolve(Ref);
    if (!Data || Data->empty()) {
        std::cerr << "[SkyRenderer] Missing panorama: " << Ref << "\n";
        return false;
    }

    int W, H, Ch;
    uint8_t* Pixels = stbi_load_from_memory(Data->data(), static_cast<int>(Data->size()), &W, &H, &Ch, 3);
    if (!Pixels) {
        std::cerr << "[SkyRenderer] stbi failed (" << Ref << "): " << stbi_failure_reason() << "\n";
        return false;
    }

    if (m_equirectTex) glDeleteTextures(1, &m_equirectTex);
    glGenTextures(1, &m_equirectTex);
    glBindTexture(GL_TEXTURE_2D, m_equirectTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, W, H, 0, GL_RGB, GL_UNSIGNED_BYTE, Pixels);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    stbi_image_free(Pixels);

    m_curSphereId = Ref;
    std::cout << "[SkyRenderer] Panorama loaded: " << Ref << "\n";
    return true;
}

// checks Lighting's children for a Sky instance — first one found
// wins (matches gen2's own "return on first match" behavior, multiple
// Sky objects is undefined territory eider way). No Sky at all ->
// ActiveSky's own default member initializers stand as-is (panorama,
// built-in null_plainsky512.jpg)
SkyRenderer::ActiveSky SkyRenderer::ResolveActiveSky() {
    ActiveSky Result;

    auto Lighting = DataModel::GetLighting();
    if (!Lighting) return Result;

    for (auto& Child : Lighting->GetChildren()) {
        auto SkyInst = std::dynamic_pointer_cast<Sky>(Child);
        if (!SkyInst) continue;

        Result.UsePanorama = SkyInst->GetUsePanorama();
        Result.PanoramaId  = SkyInst->GetSkyPanoramaId();
        Result.Ft = SkyInst->GetSkyboxFt();
        Result.Bk = SkyInst->GetSkyboxBk();
        Result.Lf = SkyInst->GetSkyboxLf();
        Result.Rt = SkyInst->GetSkyboxRt();
        Result.Up = SkyInst->GetSkyboxUp();
        Result.Dn = SkyInst->GetSkyboxDn();
        return Result;
    }

    return Result;
}

void SkyRenderer::CheckSkyObject() {
    ActiveSky Active = ResolveActiveSky();
    m_usingSphere = Active.UsePanorama;

    if (Active.UsePanorama) {
        if (!Active.PanoramaId.empty()) LoadEquirect(Active.PanoramaId);
        return;
    }

    if (Active.Ft == m_curFt && Active.Bk == m_curBk && Active.Lf == m_curLf &&
        Active.Rt == m_curRt && Active.Up == m_curUp && Active.Dn == m_curDn) {
        return; // nothing changed since last check, skip da whole reload
    }

    LoadCubemap(Active.Ft, Active.Bk, Active.Lf, Active.Rt, Active.Up, Active.Dn);
}

void SkyRenderer::RenderCubemap(const float* InvVP, float Cx, float Cy, float Cz, float DayFactor) {
    if (!m_cubemap || !m_shaderCubemap) return;

    glUseProgram(m_shaderCubemap);
    glUniformMatrix4fv(glGetUniformLocation(m_shaderCubemap, "uInvViewProj"), 1, GL_FALSE, InvVP);
    glUniform3f(glGetUniformLocation(m_shaderCubemap, "uCamPos"), Cx, Cy, Cz);
    glUniform1f(glGetUniformLocation(m_shaderCubemap, "uDayFactor"), DayFactor);
    glUniform1i(glGetUniformLocation(m_shaderCubemap, "uSkybox"), 0);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, m_cubemap);
    glBindVertexArray(m_vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glUseProgram(0);
}

void SkyRenderer::RenderSphere(const float* ViewProj4x4, float Cx, float Cy, float Cz, float DayFactor) {
    if (!m_equirectTex || !m_shaderSphere) return;

    float InvVP[16];
    if (!Mat4Inverse(ViewProj4x4, InvVP)) return;

    glUseProgram(m_shaderSphere);
    glUniformMatrix4fv(glGetUniformLocation(m_shaderSphere, "uInvViewProj"), 1, GL_FALSE, InvVP);
    glUniform3f(glGetUniformLocation(m_shaderSphere, "uCamPos"), Cx, Cy, Cz);
    glUniform1f(glGetUniformLocation(m_shaderSphere, "uDayFactor"), DayFactor);
    glUniform1i(glGetUniformLocation(m_shaderSphere, "uPanorama"), 0);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_equirectTex);
    glBindVertexArray(m_vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glUseProgram(0);
}

void SkyRenderer::Render(const float* ViewProj4x4, float CamX, float CamY, float CamZ) {
    if (!m_initialized) return;

    CheckSkyObject();

    // no Lighting instance at all shouldnt normally happen (it's a
    // default service), but fall back to "always full daylight" if
    // it's somehow missing rader dan crash on a null deref
    auto LightingInst = DataModel::GetLighting();
    float DayFactor = LightingInst ? LightingInst->GetDayFactor() : 1.f;

    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);

    if (m_usingSphere) {
        RenderSphere(ViewProj4x4, CamX, CamY, CamZ, DayFactor);
    } else {
        float InvVP[16];
        if (Mat4Inverse(ViewProj4x4, InvVP))
            RenderCubemap(InvVP, CamX, CamY, CamZ, DayFactor);
    }

    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
}