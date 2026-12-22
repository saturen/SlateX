/*
    SlateX - 2026
*/
#pragma once
#include <algorithm>
#include "Instance.hpp"
#include "RenderableRegistry.hpp"
#include "../Math/Vector2.hpp"
#include "../Math/Color3.hpp"
#include "../Reflection/Reflection.hpp"
#include "../Reflection/PropTraits.hpp"
#include "../Reflection/EnumRegistry.hpp"

// Enum.NormalId — values match Roblox exactly (Right=0, Top=1, Back=2,
// Left=3, Bottom=4, Front=5), int-backed props so `decal.Face = Enum.NormalId.Front` just works
enum class NormalIdEnum : int { Right = 0, Top = 1, Back = 2, Left = 3, Bottom = 4, Front = 5 };
SLATE_ENUM("NormalId", NormalIdEnum)

// Decal — Roblox parity minus da PBR map stack (no Metalness/Normal/
// Roughness/Emissive, no deprecated Shiny/Specular/Texture). Roblox
// keeps a ContentId + Content twin per map; we store ONE string and
// register both names against it, so `Decal.ColorMap` and
// `Decal.ColorMapContent` are da same storage — no Content object type
// needed, same trick Sky uses for its ids
class Decal : public Instance {
public:
    Decal() : Instance("Decal") {}

    int GetFace() const { return m_face; }
    void SetFace(int v) { m_face = v; NotifyChanged("Face"); }

    std::string GetColorMap() const { return m_colorMap; }
    void SetColorMap(std::string v) { m_colorMap = std::move(v); NotifyChanged("ColorMap"); }

    std::string GetColorMapContent() const { return m_colorMap; }
    void SetColorMapContent(std::string v) { m_colorMap = std::move(v); NotifyChanged("ColorMapContent"); }

    std::string GetTextureBackContent() const { return m_textureBack; }
    void SetTextureBackContent(std::string v) { m_textureBack = std::move(v); NotifyChanged("TextureBackContent"); }

    float GetTransparency() const { return m_transparency; }
    void  SetTransparency(float v) {
        m_transparency = std::clamp(v, 0.f, 1.f);
        NotifyChanged("Transparency");
    }

    // client-local fade, never replicated (Roblox semantics) — consumed by
    // da decal pass as an alpha multiplier, no change notification on purpose
    float GetLocalTransparencyModifier() const { return m_localTransparency; }
    void  SetLocalTransparencyModifier(float v) { m_localTransparency = std::clamp(v, 0.f, 1.f); }

    Color3 GetColor3() const { return m_color; }
    void   SetColor3(Color3 v) { m_color = v; NotifyChanged("Color3"); }

    Vector2 GetUVOffset() const { return m_uvOffset; }
    void    SetUVOffset(Vector2 v) { m_uvOffset = v; NotifyChanged("UVOffset"); }

    Vector2 GetUVScale() const { return m_uvScale; }
    void    SetUVScale(Vector2 v) { m_uvScale = v; NotifyChanged("UVScale"); }

    float GetRotation() const { return m_rotation; }
    void  SetRotation(float v) { m_rotation = v; NotifyChanged("Rotation"); }

    int GetZIndex() const { return m_zIndex; }
    void SetZIndex(int v) { m_zIndex = v; NotifyChanged("ZIndex"); }

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "Decal") return true;
        return Instance::IsA(ClassName);
    }

    ~Decal() override {
        if (m_regIndex != RenderableRegistry::kInvalid)
            RenderableRegistry::Get().Remove(m_renderType, this, m_regIndex);
    }

protected:
    void OnWorkspaceEnter() override { RenderableRegistry::Get().Add(m_renderType, this, m_regIndex); }
    void OnWorkspaceLeave() override { RenderableRegistry::Get().Remove(m_renderType, this, m_regIndex); }

private:
    int      m_face = static_cast<int>(NormalIdEnum::Front);
    std::string m_colorMap;
    std::string m_textureBack;
    float   m_transparency = 0.f;
    float   m_localTransparency = 0.f;
    Color3  m_color = Color3(1.f, 1.f, 1.f);
    Vector2 m_uvOffset{0.f, 0.f};
    Vector2 m_uvScale{1.f, 1.f};
    float   m_rotation = 0.f;
    int     m_zIndex = 1;

    RenderableType m_renderType = RenderableType::Decal;
    uint32_t       m_regIndex   = RenderableRegistry::kInvalid;
};

SLATE_CLASS_BEGIN(Decal, Instance)
    SLATE_PROP(Decal, "Face",                     GetFace,                     SetFace)
    SLATE_PROP(Decal, "ColorMap",                 GetColorMap,                 SetColorMap)
    SLATE_PROP(Decal, "ColorMapContent",          GetColorMapContent,          SetColorMapContent)
    SLATE_PROP(Decal, "TextureBackContent",       GetTextureBackContent,       SetTextureBackContent)
    SLATE_PROP(Decal, "Transparency",             GetTransparency,             SetTransparency)
    SLATE_PROP_NOREP(Decal, "LocalTransparencyModifier", GetLocalTransparencyModifier, SetLocalTransparencyModifier)
    SLATE_PROP(Decal, "Color3",                   GetColor3,                   SetColor3)
    SLATE_PROP(Decal, "UVOffset",                 GetUVOffset,                 SetUVOffset)
    SLATE_PROP(Decal, "UVScale",                  GetUVScale,                  SetUVScale)
    SLATE_PROP(Decal, "Rotation",                 GetRotation,                 SetRotation)
    SLATE_PROP(Decal, "ZIndex",                   GetZIndex,                   SetZIndex)
SLATE_CLASS_END(Decal, Instance)
