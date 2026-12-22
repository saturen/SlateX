/*
    SlateX - 2026
*/
#pragma once
#include <GLES3/gl3.h>
#include <cstdint>
#include <vector>

// PartInstances — instancing plumbing shared by PartRenderer and
// ShadowMapRenderer. Motivation: da old renderers did 2-4 GL calls
// PER PART per pass (uniform traffic + glDrawElements), and on ANGLE
// every single one of dose calls costs ~30us of CPU — 406 parts was
// 2,500 calls and a 92ms frame while da GPU itself was basically idle.
// Instancing flips it: build all per-part data on da CPU, upload ONE
// buffer, draw everything in ONE call. Submission cost stops growing
// wif scene size entirely.
//
// One PartInstance per part: model matrix + color + alpha, 80 bytes,
// plain vertex-attrib memory (no std140 rules here, floats pack tight).
struct PartInstance {
    float Model[16];   // column-major T*R*S — same layout BuildModelMatrix writes
    float Color[3];
    float Alpha;
};

// Owns a unit cube (VBO/EBO) + one instance buffer + da VAO binding
// dem together. Plain class, NOT a singleton — PartRenderer keeps two
// (opaque + transparent), ShadowMapRenderer keeps one. Each has its
// own VAO but da layout is identical, so da same shaders/programs
// work against any of dem.
class PartInstanceMesh {
public:
    void Init();
    void Shutdown();
    bool IsReady() const { return m_vao != 0; }

    // uploads Count instances (clamped to kMaxInstances), returns how
    // many actually made it — always draw wif da returned count
    uint32_t Upload(const PartInstance* Data, uint32_t Count);
    void Draw(uint32_t Count) const;

private:
    // 65536 * 80b ≈ 5MB VRAM per mesh — cheap, raise if you ever hit it
    static constexpr uint32_t kMaxInstances = 65536;

    GLuint m_cubeVbo      = 0;
    GLuint m_ebo          = 0;
    GLuint m_instanceVbo  = 0;
    GLuint m_vao          = 0;
};