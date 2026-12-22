/*
    SlateX - 2026
*/
#include "TextureCache.hpp"
#include "../Engine/JoinScript/ContentResolver.hpp"

#define STB_IMAGE_IMPLEMENTATION
#include "Vendor/stb_image.h"

#include <iostream>

GLuint TextureCache::Get(const std::string& Ref) {
    if (Ref.empty()) return 0;

    auto It = m_cache.find(Ref);
    if (It != m_cache.end()) return It->second;

    if (m_failed.count(Ref)) return 0;

    auto Data = ContentResolver::Resolve(Ref);
    if (!Data || Data->empty()) {
        m_failed.insert(Ref);
        std::cerr << "[TextureCache] cant resolve '" << Ref << "'\n";
        return 0;
    }

    int W = 0, H = 0, Ch = 0;
    uint8_t* Pixels = stbi_load_from_memory(Data->data(), static_cast<int>(Data->size()), &W, &H, &Ch, 4);
    if (!Pixels) {
        m_failed.insert(Ref);
        std::cerr << "[TextureCache] stbi failed (" << Ref << ", " << Data->size() << " bytes): " << stbi_failure_reason() << "\n";
        return 0;
    }

    GLuint Tex = 0;
    glGenTextures(1, &Tex);
    glBindTexture(GL_TEXTURE_2D, Tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, Pixels);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glBindTexture(GL_TEXTURE_2D, 0);
    stbi_image_free(Pixels);

    m_cache[Ref] = Tex;
    return Tex;
}

void TextureCache::Shutdown() {
    for (auto& [Ref, Tex] : m_cache)
        if (Tex) glDeleteTextures(1, &Tex);
    m_cache.clear();
    m_failed.clear();
}
