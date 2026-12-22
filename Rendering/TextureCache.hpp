/*
    SlateX - 2026
*/
#pragma once
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <GLES3/gl3.h>

// TextureCache — decal/clothing textures keyed by content ref
// (slxcontent://path or slxid://id, same schemes ContentResolver
// handles for Sky). Successful loads live for da process lifetime;
// failed refs stay dead too — no retry until da id string changes
class TextureCache {
public:
    static TextureCache& Get() { static TextureCache C; return C; }

    GLuint Get(const std::string& Ref);

    void Shutdown();

private:
    TextureCache() = default;
    std::unordered_map<std::string, GLuint> m_cache;
    std::unordered_set<std::string> m_failed;
};
