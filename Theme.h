#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace monofix::ui
{
namespace Col
{
    inline const juce::Colour bg        { 0xff101215 };
    inline const juce::Colour panel     { 0xff181b20 };
    inline const juce::Colour panelEdge { 0xff2a2f38 };
    inline const juce::Colour well      { 0xff0c0e11 };
    inline const juce::Colour grid      { 0xff2b3039 };
    inline const juce::Colour text      { 0xffe9edf2 };
    inline const juce::Colour textDim   { 0xff8b94a3 };
    inline const juce::Colour textFaint { 0xff5c6472 };

    inline const juce::Colour mono      { 0xff36c6ff };   // Mono Bass (cyan) - same colour on the correlator
    inline const juce::Colour width     { 0xffffb03a };   // width (amber)
    inline const juce::Colour align     { 0xffb48cff };   // alignment (violet)
    inline const juce::Colour monitor   { 0xff47e08c };   // monitoring (green)
    inline const juce::Colour bypass    { 0xffff5a3c };

    inline const juce::Colour good      { 0xff3fd47e };
    inline const juce::Colour warn      { 0xffffc53d };
    inline const juce::Colour orange    { 0xffff8a3d };
    inline const juce::Colour bad       { 0xffff4458 };
}

inline float stringWidth (const juce::Font& f, const juce::String& text)
{
   #if JUCE_MAJOR_VERSION >= 8
    return juce::GlyphArrangement::getStringWidth (f, text);
   #else
    return f.getStringWidthFloat (text);
   #endif
}

inline juce::Font font (float size, bool bold = false)
{
   #if JUCE_MAJOR_VERSION >= 8
    return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
   #else
    return juce::Font (size, bold ? juce::Font::bold : juce::Font::plain);
   #endif
}

/** Correlation value -> colour (green = mono-safe, red = phase problem). */
inline juce::Colour correlationColour (float r)
{
    if (r >= 0.6f) return Col::good;
    if (r >= 0.2f) return Col::warn;
    if (r >= 0.0f) return Col::orange;
    return Col::bad;
}

class LookAndFeel final : public juce::LookAndFeel_V4
{
public:
    LookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&,
                               bool highlighted, bool down) override;

    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    juce::Font getLabelFont (juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Font getPopupMenuFont() override;

    void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown,
                       int buttonX, int buttonY, int buttonW, int buttonH, juce::ComboBox&) override;

    void drawTooltip (juce::Graphics&, const juce::String& text, int width, int height) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos,
                                           juce::Rectangle<int> parentArea) override;
};
} // namespace monofix::ui
