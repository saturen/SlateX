/*
    SlateX - 2026
*/
#pragma once
#include "GuiButton.hpp"
#include "TextLabel.hpp" 
#include "../Math/Color3.hpp"
#include "../Reflection/Reflection.hpp"
#include "../../Network/Shared/Signal.hpp"

#include "../Reflection/PropTraits.hpp"

// TODO:: make a reflection for dynamic regestration of Enums idiot
// and types too 

class TextButton : public GuiButton {
public:
    TextButton() : GuiButton("TextButton") {}
    Signal Activated;
    Signal MouseButton1Click;
    Signal MouseButton2Click;
    std::string GetText() const { return m_text; }
    void SetText(const std::string& v) { m_text = v; NotifyChanged("Text"); }

    Color3 GetTextColor3() const { return m_textColor3; }
    void SetTextColor3(Color3 v) { m_textColor3 = v; NotifyChanged("TextColor3"); }

    float GetTextTransparency() const { return m_textTransparency; }
    void SetTextTransparency(float v) {
        m_textTransparency = std::clamp(v, 0.f, 1.f);
        NotifyChanged("TextTransparency");
    }

    int GetTextSize() const { return m_textSize; }
    void SetTextSize(int v) { m_textSize = v; NotifyChanged("TextSize"); }

    bool GetTextScaled() const { return m_textScaled; }
    void SetTextScaled(bool v) { m_textScaled = v; NotifyChanged("TextScaled"); }

    std::string GetFont() const { return m_font; }
    void SetFont(const std::string& v) { m_font = v; NotifyChanged("Font"); }

    bool GetTextWrapped() const { return m_textWrapped; }
    void SetTextWrapped(bool v) { m_textWrapped = v; NotifyChanged("TextWrapped"); }

    TextXAlignment GetTextXAlignment() const { return m_textXAlignment; }
    void SetTextXAlignment(TextXAlignment v) { m_textXAlignment = v; NotifyChanged("TextXAlignment"); }

    TextYAlignment GetTextYAlignment() const { return m_textYAlignment; }
    void SetTextYAlignment(TextYAlignment v) { m_textYAlignment = v; NotifyChanged("TextYAlignment"); }

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "TextButton") return true;
        return GuiButton::IsA(ClassName);
    }

private:
    std::string    m_text;
    Color3         m_textColor3       = Color3(0.f, 0.f, 0.f);
    float          m_textTransparency = 0.f;
    int            m_textSize         = 14;
    bool           m_textScaled       = false;
    std::string    m_font             = "SourceSans";
    bool           m_textWrapped      = false;
    TextXAlignment m_textXAlignment   = TextXAlignment::Center;
    TextYAlignment m_textYAlignment   = TextYAlignment::Center;
};

SLATE_CLASS_BEGIN(TextButton, GuiButton)
    SLATE_PROP(TextButton, "Text",             GetText,             SetText)
    SLATE_PROP(TextButton, "TextColor3",       GetTextColor3,       SetTextColor3)
    SLATE_PROP(TextButton, "TextTransparency", GetTextTransparency, SetTextTransparency)
    SLATE_PROP(TextButton, "TextSize",         GetTextSize,         SetTextSize)
    SLATE_PROP(TextButton, "TextScaled",       GetTextScaled,       SetTextScaled)
    SLATE_PROP(TextButton, "Font",             GetFont,             SetFont)
    SLATE_PROP(TextButton, "TextWrapped",      GetTextWrapped,      SetTextWrapped)
    SLATE_PROP(TextButton, "TextXAlignment",   GetTextXAlignment,   SetTextXAlignment)
    SLATE_PROP(TextButton, "TextYAlignment",   GetTextYAlignment,   SetTextYAlignment)
SLATE_CLASS_END(TextButton, GuiButton, GuiObject, GuiBase2d, Instance)
// SLATE_CLASS_END(TextLabel, GuiLabel, GuiObject, GuiBase2d, Instance)
