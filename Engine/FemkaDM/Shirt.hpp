/*
    SlateX - 2026
*/
#pragma once
#include "Clothing.hpp"

// Shirt — covers torso + arms, takes priority over Pants on da torso
// (da decal pass enforces dat), sibling of a Humanoid in practice.
// Same ContentId/Content twin trick as Decal: one string, two names
class Shirt : public Clothing {
public:
    Shirt() : Clothing("Shirt") {}

    std::string GetShirtTemplate() const { return m_template; }
    void SetShirtTemplate(std::string v) { m_template = std::move(v); NotifyChanged("ShirtTemplate"); }

    std::string GetShirtTemplateContent() const { return m_template; }
    void SetShirtTemplateContent(std::string v) { m_template = std::move(v); NotifyChanged("ShirtTemplateContent"); }

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "Shirt") return true;
        return Clothing::IsA(ClassName);
    }

private:
    std::string m_template;
};

SLATE_CLASS_BEGIN(Shirt, Clothing)
    SLATE_PROP(Shirt, "ShirtTemplate",        GetShirtTemplate,        SetShirtTemplate)
    SLATE_PROP(Shirt, "ShirtTemplateContent", GetShirtTemplateContent, SetShirtTemplateContent)
SLATE_CLASS_END(Shirt, Clothing, Instance)
