/*
    SlateX - 2026
*/
#include "MeshGpuCache.hpp"
#include <iostream>

MeshGpuCache& MeshGpuCache::Get() {
    static MeshGpuCache Instance;
    return Instance;
}

void MeshGpuCache::Init() {
    if (m_initialized) return;
    BuildBox();
    m_initialized = true;
    std::cout << "[MeshGpuCache] Ready (Box only for now)\n";
}

// юнит-куб (грань = 1), центр в начале координат — Size парта применяется
// как scale в model-матрице, так что сам меш ВСЕГДА единичный.
// 24 вершины (а не 8) — по 4 на грань, чтобы у каждой грани была своя
// плоская нормаль, а не усреднённая, иначе освещение поедет по швам.
void MeshGpuCache::BuildBox() {
    // pos.xyz, normal.xyz
    static const float Verts[] = {
        // +X
         0.5f,-0.5f,-0.5f,  1,0,0,
         0.5f, 0.5f,-0.5f,  1,0,0,
         0.5f, 0.5f, 0.5f,  1,0,0,
         0.5f,-0.5f, 0.5f,  1,0,0,
        // -X
        -0.5f,-0.5f, 0.5f, -1,0,0,
        -0.5f, 0.5f, 0.5f, -1,0,0,
        -0.5f, 0.5f,-0.5f, -1,0,0,
        -0.5f,-0.5f,-0.5f, -1,0,0,
        // +Y
        -0.5f, 0.5f,-0.5f,  0,1,0,
        -0.5f, 0.5f, 0.5f,  0,1,0,
         0.5f, 0.5f, 0.5f,  0,1,0,
         0.5f, 0.5f,-0.5f,  0,1,0,
        // -Y
        -0.5f,-0.5f, 0.5f,  0,-1,0,
        -0.5f,-0.5f,-0.5f,  0,-1,0,
         0.5f,-0.5f,-0.5f,  0,-1,0,
         0.5f,-0.5f, 0.5f,  0,-1,0,
        // +Z
        -0.5f,-0.5f, 0.5f,  0,0,1,
         0.5f,-0.5f, 0.5f,  0,0,1,
         0.5f, 0.5f, 0.5f,  0,0,1,
        -0.5f, 0.5f, 0.5f,  0,0,1,
        // -Z
         0.5f,-0.5f,-0.5f,  0,0,-1,
        -0.5f,-0.5f,-0.5f,  0,0,-1,
        -0.5f, 0.5f,-0.5f,  0,0,-1,
         0.5f, 0.5f,-0.5f,  0,0,-1,
    };

    static const uint16_t Indices[] = {
         0, 1, 2,  0, 2, 3,  // +X
         4, 5, 6,  4, 6, 7,  // -X
         8, 9,10,  8,10,11,  // +Y
        12,13,14, 12,14,15,  // -Y
        16,17,18, 16,18,19,  // +Z
        20,21,22, 20,22,23,  // -Z
    };

    glGenVertexArrays(1, &m_box.vao);
    glGenBuffers(1, &m_box.vbo);
    glGenBuffers(1, &m_box.ebo);

    glBindVertexArray(m_box.vao);

    glBindBuffer(GL_ARRAY_BUFFER, m_box.vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(Verts), Verts, GL_STATIC_DRAW);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_box.ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(Indices), Indices, GL_STATIC_DRAW);

    // layout(location=0) aPos, layout(location=1) aNormal — см. default.glsl
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));

    glBindVertexArray(0);

    m_box.vertCount  = 24;
    m_box.indexCount = 36;
}

void MeshGpuCache::Shutdown() {
    if (m_box.vao) glDeleteVertexArrays(1, &m_box.vao);
    if (m_box.vbo) glDeleteBuffers(1, &m_box.vbo);
    if (m_box.ebo) glDeleteBuffers(1, &m_box.ebo);
    m_box = GpuMesh{};
    m_initialized = false;
    std::cout << "[MeshGpuCache] Shutdown\n";
}