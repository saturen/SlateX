/*
    SlateX - 2026
*/
#pragma once
#include <GLES3/gl3.h>
#include <cstdint>

// GpuMesh — VAO + сколько индексов/вершин рисовать
struct GpuMesh {
    GLuint   vao        = 0;
    GLuint   vbo        = 0;
    GLuint   ebo        = 0;
    uint32_t vertCount  = 0;
    uint32_t indexCount = 0;
};

// MeshGpuCache — пока умеет только Box, потому что в FemkaDM нет ещё
// SpecialMesh/Head/Cylinder (см. gen2 PartRenderer, там это уже было —
// перетащим сюда, когда в DataModel появится сам класс SpecialMesh).
// Каждый BasePart рисуется как кубик, отмасштабированный его Size.
class MeshGpuCache {
public:
    static MeshGpuCache& Get();

    void Init();
    void Shutdown();

    const GpuMesh& GetBox() const { return m_box; }

private:
    MeshGpuCache() = default;

    void BuildBox();

    GpuMesh m_box;
    bool    m_initialized = false;
};