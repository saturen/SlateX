/*
    SlateX - 2026
*/
#pragma once
#include <GLES3/gl3.h>
#include <unordered_map>
#include <vector>
#include "PartInstances.hpp"

// PartRenderer — рисует все BasePart из Workspace, instanced.
//
// Старая версия делала 4 GL-вызова на деталь (color, alpha, uModel,
// draw) — на ANGLE это ~30µs за вызов, и 406 деталей съедали 50ms.
// Теперь один проход по реестру собирает PartInstance-массив
// (с frustum-куллингом), грузится одним glBufferSubData и рисуется
// ОДНИМ glDrawElementsInstanced. Opaque и transparent идут отдельными
// батчами: opaque без блендинга, transparent отсортирован
// back-to-front. Программа по-прежнему берётся у ShaderService каждый
// кадр (hot-swap slot 1 работает как раньше — но кастомный шейдер
// теперь читает атрибуты инстансов iModel/iColor/iAlpha вместо
// юниформ uModel/uColor/uAlpha, см. секции vertex_part/fragment_part).
class PartRenderer {
public:
    static PartRenderer& Get();

    void Init();
    void Render(const float* ViewProj4x4, float CamX, float CamY, float CamZ);
    void Shutdown();

    bool IsReady() const { return m_initialized; }

private:
    PartRenderer() = default;

    // cached uniform locations, keyed by program id — ShaderService can
    // hot-swap slot 1 any frame, so da cache refills itself on first
    // sight of a program instead of being filled once at startup
    struct Uniforms {
        GLint ViewProj, LightViewProj, LightDir, LightColor, Ambient,
              OutdoorAmbient, Brightness, ShadowMap, Time,
              ShadowDepthRange, ShadowTexelWorld, ShadowMapCmp;
    };
    const Uniforms& GetUniforms(GLuint Prog);

    PartInstanceMesh m_meshOpaque;
    PartInstanceMesh m_meshTransparent;

    struct TransEntry { PartInstance Inst; float Dist2; };
    std::vector<TransEntry>   m_transList;   // built unsorted, w/ camera dist
    std::vector<PartInstance> m_opaqueList;
    std::vector<PartInstance> m_transFlat;   // sorted copy fed to Upload

    std::unordered_map<GLuint, Uniforms> m_uniformCache;
    bool m_initialized = false;
};