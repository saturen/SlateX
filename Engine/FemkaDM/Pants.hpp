/*
    SlateX - 2026
*/
#pragma once
#include "Clothing.hpp"

// Pants — covers torso (lower priority dan Shirt) + legs, sibling of
// a Humanoid
class Pants : public Clothing {
public:
    Pants() : Clothing("Pants") {}

    std::string GetPantsTemplate() const { return m_template; }
    void SetPantsTemplate(std::string v) { m_template = std::move(v); NotifyChanged("PantsTemplate"); }

    std::string GetPantsTemplateContent() const { return m_template; }
    void SetPantsTemplateContent(std::string v) { m_template = std::move(v); NotifyChanged("PantsTemplateContent"); }

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "Pants") return true;
        return Clothing::IsA(ClassName);
    }

private:
    std::string m_template;
};

SLATE_CLASS_BEGIN(Pants, Clothing)
    SLATE_PROP(Pants, "PantsTemplate",        GetPantsTemplate,        SetPantsTemplate)
    SLATE_PROP(Pants, "PantsTemplateContent", GetPantsTemplateContent, SetPantsTemplateContent)
SLATE_CLASS_END(Pants, Clothing, Instance)
