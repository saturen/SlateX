/*
    SlateX - 2026
*/
#include "PartInstances.hpp"
#include <cstring>

// Unit cube, HALF-EXTENT 0.5 — so instance scale = Size gives true stud
// dimensions, matching MeshGpuCache's box convention. 24 verts (4 per
// face) wif face normals, CCW winding seen from outside (GL default
// front face — pairs wif PartRenderer's glCullFace(GL_BACK)).
static const float kCubeVerts[24 * 6] = {
    // +X
     .5f,-.5f, .5f,  1,0,0,   .5f,-.5f,-.5f,  1,0,0,   .5f, .5f,-.5f,  1,0,0,   .5f, .5f, .5f,  1,0,0,
    // -X
    -.5f,-.5f,-.5f, -1,0,0,  -.5f,-.5f, .5f, -1,0,0,  -.5f, .5f, .5f, -1,0,0,  -.5f, .5f,-.5f, -1,0,0,
    // +Y
    -.5f, .5f, .5f,  0,1,0,   .5f, .5f, .5f,  0,1,0,   .5f, .5f,-.5f,  0,1,0,  -.5f, .5f,-.5f,  0,1,0,
    // -Y
    -.5f,-.5f,-.5f,  0,-1,0,  .5f,-.5f,-.5f,  0,-1,0,  .5f,-.5f, .5f,  0,-1,0,  -.5f,-.5f, .5f,  0,-1,0,
    // +Z
    -.5f,-.5f, .5f,  0,0,1,   .5f,-.5f, .5f,  0,0,1,   .5f, .5f, .5f,  0,0,1,  -.5f, .5f, .5f,  0,0,1,
    // -Z
     .5f,-.5f,-.5f,  0,0,-1, -.5f,-.5f,-.5f,  0,0,-1, -.5f, .5f,-.5f,  0,0,-1,  .5f, .5f,-.5f,  0,0,-1,
};

static const uint16_t kCubeIdx[36] = {
    0,1,2, 0,2,3,   4,5,6, 4,6,7,    8,9,10, 8,10,11,  12,13,14, 12,14,15,
    16,17,18, 16,18,19,              20,21,22, 20,22,23,
};

void PartInstanceMesh::Init() {
    if (m_vao) return;

    glGenVertexArrays(1, &m_vao);
    glBindVertexArray(m_vao);

    // cube geometry — locations 0 (pos) + 1 (normal), per-vertex
    glGenBuffers(1, &m_cubeVbo);
    glBindBuffer(GL_ARRAY_BUFFER, m_cubeVbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(kCubeVerts), kCubeVerts, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float),
                          (void*)(3 * sizeof(float)));

    glGenBuffers(1, &m_ebo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(kCubeIdx), kCubeIdx, GL_STATIC_DRAW);

    // instance stream — locations 2..5 (mat4 columns), 6 (color), 7 (alpha).
    // divisor 1 = advance once per INSTANCE instead of per vertex
    glGenBuffers(1, &m_instanceVbo);
    glBindBuffer(GL_ARRAY_BUFFER, m_instanceVbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(PartInstance) * (size_t)kMaxInstances,
                 nullptr, GL_STREAM_DRAW);

    constexpr GLsizei Stride = (GLsizei)sizeof(PartInstance);
    for (int i = 0; i < 4; i++) {
        glEnableVertexAttribArray(2 + i);
        glVertexAttribPointer(2 + i, 4, GL_FLOAT, GL_FALSE, Stride,
                              (void*)(sizeof(float) * 4 * i));
        glVertexAttribDivisor(2 + i, 1);
    }
    glEnableVertexAttribArray(6);
    glVertexAttribPointer(6, 3, GL_FLOAT, GL_FALSE, Stride,
                          (void*)(sizeof(float) * 16));
    glVertexAttribDivisor(6, 1);
    glEnableVertexAttribArray(7);
    glVertexAttribPointer(7, 1, GL_FLOAT, GL_FALSE, Stride,
                          (void*)(sizeof(float) * 19));
    glVertexAttribDivisor(7, 1);

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
}

void PartInstanceMesh::Shutdown() {
    if (m_vao)          glDeleteVertexArrays(1, &m_vao);
    if (m_cubeVbo)      glDeleteBuffers(1, &m_cubeVbo);
    if (m_ebo)          glDeleteBuffers(1, &m_ebo);
    if (m_instanceVbo)  glDeleteBuffers(1, &m_instanceVbo);
    m_vao = m_cubeVbo = m_ebo = m_instanceVbo = 0;
}

uint32_t PartInstanceMesh::Upload(const PartInstance* Data, uint32_t Count) {
    if (!m_vao || !Data || !Count) return 0;
    if (Count > kMaxInstances) Count = kMaxInstances;

    glBindBuffer(GL_ARRAY_BUFFER, m_instanceVbo);
    glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(PartInstance) * (size_t)Count, Data);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    return Count;
}

void PartInstanceMesh::Draw(uint32_t Count) const {
    if (!m_vao || !Count) return;
    glBindVertexArray(m_vao);
    glDrawElementsInstanced(GL_TRIANGLES, 36, GL_UNSIGNED_SHORT, nullptr, Count);
}