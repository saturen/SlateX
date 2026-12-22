/*
    SlateX - 2026
*/
#pragma once
#include "GuiLabel.hpp"
#include "../Math/Color3.hpp"
#include "../Reflection/Reflection.hpp"
#include "../Reflection/PropTraits.hpp"
#include "../Reflection/EnumRegistry.hpp"

enum class TextXAlignment {
    Left = 0,
    Center = 1,
    Right = 2
};

enum class TextYAlignment {
    Top = 0,
    Center = 1,
    Bottom = 2
};

template <>
struct PropTraits<TextXAlignment> {
    static constexpr auto kType = PropTraits<int>::kType;
    static sol::object ToLua(TextXAlignment v, lua_State* L) {
        return PropTraits<int>::ToLua(static_cast<int>(v), L);
    }
    static std::optional<TextXAlignment> FromLua(const sol::object& v) {
        if (auto res = PropTraits<int>::FromLua(v))
            return static_cast<TextXAlignment>(*res);
        return std::nullopt;
    }
    static std::string Serialize(TextXAlignment v) {
        return PropTraits<int>::Serialize(static_cast<int>(v));
    }
    static TextXAlignment Deserialize(const std::string& s) {
        return static_cast<TextXAlignment>(PropTraits<int>::Deserialize(s));
    }
};

template <>
struct PropTraits<TextYAlignment> {
    static constexpr auto kType = PropTraits<int>::kType;
    static sol::object ToLua(TextYAlignment v, lua_State* L) {
        return PropTraits<int>::ToLua(static_cast<int>(v), L);
    }
    static std::optional<TextYAlignment> FromLua(const sol::object& v) {
        if (auto res = PropTraits<int>::FromLua(v))
            return static_cast<TextYAlignment>(*res);
        return std::nullopt;
    }
    static std::string Serialize(TextYAlignment v) {
        return PropTraits<int>::Serialize(static_cast<int>(v));
    }
    static TextYAlignment Deserialize(const std::string& s) {
        return static_cast<TextYAlignment>(PropTraits<int>::Deserialize(s));
    }
};

class TextLabel : public GuiLabel {
public:
    TextLabel() : GuiLabel("TextLabel") {}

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
        if (ClassName == "TextLabel") return true;
        return GuiLabel::IsA(ClassName);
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

SLATE_CLASS_BEGIN(TextLabel, GuiLabel)
    SLATE_PROP(TextLabel, "Text",             GetText,             SetText)
    SLATE_PROP(TextLabel, "TextColor3",       GetTextColor3,       SetTextColor3)
    SLATE_PROP(TextLabel, "TextTransparency", GetTextTransparency, SetTextTransparency)
    SLATE_PROP(TextLabel, "TextSize",         GetTextSize,         SetTextSize)
    SLATE_PROP(TextLabel, "TextScaled",       GetTextScaled,       SetTextScaled)
    SLATE_PROP(TextLabel, "Font",             GetFont,             SetFont)
    SLATE_PROP(TextLabel, "TextWrapped",      GetTextWrapped,      SetTextWrapped)
    SLATE_PROP(TextLabel, "TextXAlignment",   GetTextXAlignment,   SetTextXAlignment)
    SLATE_PROP(TextLabel, "TextYAlignment",   GetTextYAlignment,   SetTextYAlignment)
SLATE_CLASS_END(TextLabel, GuiLabel, GuiObject, GuiBase2d, Instance)

SLATE_ENUM("TextXAlignment", TextXAlignment)
SLATE_ENUM("TextYAlignment", TextYAlignment)