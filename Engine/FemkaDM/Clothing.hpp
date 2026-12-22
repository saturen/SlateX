/*
    SlateX - 2026
*/
#pragma once
#include "Instance.hpp"
#include "RenderableRegistry.hpp"
#include "../Math/Color3.hpp"
#include "../Reflection/Reflection.hpp"
#include "../Reflection/PropTraits.hpp"

// Clothing — Roblox's abstract base for Shirt/Pants. Not creatable
// from Lua (Instance.new("Clothing") errors dere too), factory stays
// registered so loaders/Clone can construct real derived types
class Clothing : public Instance {
public:
    explicit Clothing(const std::string& ClassName = "Clothing") : Instance(ClassName) {}

    Color3 GetColor3() const { return m_color; }
    void   SetColor3(Color3 v) { m_color = v; NotifyChanged("Color3"); }

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "Clothing") return true;
        return Instance::IsA(ClassName);
    }

    ~Clothing() override {
        if (m_regIndex != RenderableRegistry::kInvalid)
            RenderableRegistry::Get().Remove(m_renderType, this, m_regIndex);
    }

protected:
    void OnWorkspaceEnter() override { RenderableRegistry::Get().Add(m_renderType, this, m_regIndex); }
    void OnWorkspaceLeave() override { RenderableRegistry::Get().Remove(m_renderType, this, m_regIndex); }

    RenderableType m_renderType = RenderableType::Clothing;
    uint32_t       m_regIndex   = RenderableRegistry::kInvalid;

private:
    Color3 m_color = Color3(1.f, 1.f, 1.f);
};

SLATE_CLASS_BEGIN(Clothing, Instance)
    SLATE_PROP(Clothing, "Color3", GetColor3, SetColor3)
SLATE_NON_CREATABLE(Clothing, Instance)
