#include "Theme.h"

namespace monofix::ui
{
LookAndFeel::LookAndFeel()
{
    using namespace juce;

    setColour (ResizableWindow::backgroundColourId, Col::bg);

    setColour (TextButton::buttonColourId,   Col::panel);
    setColour (TextButton::buttonOnColourId, Col::mono);
    setColour (TextButton::textColourOffId,  Col::textDim);
    setColour (TextButton::textColourOnId,   Col::bg);

    setColour (Slider::rotarySliderFillColourId,    Col::mono);
    setColour (Slider::rotarySliderOutlineColourId, Col::grid);
    setColour (Slider::textBoxTextColourId,         Col::text);
    setColour (Slider::textBoxBackgroundColourId,   Colours::transparentBlack);
    setColour (Slider::textBoxOutlineColourId,      Colours::transparentBlack);
    setColour (Slider::textBoxHighlightColourId,    Col::mono.withAlpha (0.35f));

    setColour (Label::textColourId,            Col::text);
    setColour (Label::textWhenEditingColourId, Col::text);
    setColour (Label::outlineWhenEditingColourId, Col::mono);
    setColour (TextEditor::backgroundColourId, Col::well);
    setColour (TextEditor::textColourId,       Col::text);
    setColour (TextEditor::highlightColourId,  Col::mono.withAlpha (0.35f));
    setColour (CaretComponent::caretColourId,  Col::mono);

    setColour (ComboBox::backgroundColourId, Col::well);
    setColour (ComboBox::textColourId,       Col::text);
    setColour (ComboBox::outlineColourId,    Col::panelEdge);
    setColour (ComboBox::arrowColourId,      Col::textDim);

    setColour (PopupMenu::backgroundColourId,            Col::panel);
    setColour (PopupMenu::textColourId,                  Col::text);
    setColour (PopupMenu::highlightedBackgroundColourId, Col::mono);
    setColour (PopupMenu::highlightedTextColourId,       Col::bg);

    setColour (TooltipWindow::backgroundColourId, Col::well);
    setColour (TooltipWindow::textColourId,       Col::text);
    setColour (TooltipWindow::outlineColourId,    Col::panelEdge);
}

void LookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                    float startAngle, float endAngle, juce::Slider& s)
{
    using namespace juce;

    const auto bounds = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
    const float radius = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto  c      = bounds.getCentre();
    const auto  accent = s.findColour (Slider::rotarySliderFillColourId)
                          .withMultipliedAlpha (s.isEnabled() ? 1.0f : 0.35f);

    const float trackW = jmax (3.0f, radius * 0.13f);
    const float arcR   = radius - trackW * 0.5f;

    // track
    Path track;
    track.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
    g.setColour (Col::grid);
    g.strokePath (track, PathStrokeType (trackW, PathStrokeType::curved, PathStrokeType::rounded));

    // value arc (from the centre for bipolar controls such as ALIGN)
    const bool  bipolar = (bool) s.getProperties().getWithDefault ("bipolar", false);
    const float angle   = startAngle + pos * (endAngle - startAngle);
    const float from    = bipolar ? (startAngle + endAngle) * 0.5f : startAngle;

    if (std::abs (angle - from) > 0.001f)
    {
        Path value;
        value.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, jmin (from, angle), jmax (from, angle), true);
        g.setColour (accent);
        g.strokePath (value, PathStrokeType (trackW, PathStrokeType::curved, PathStrokeType::rounded));
    }

    // body
    const float bodyR = radius - trackW * 2.0f;
    g.setGradientFill (ColourGradient (Colour (0xff2c313a), c.x, c.y - bodyR,
                                       Colour (0xff15181c), c.x, c.y + bodyR, false));
    g.fillEllipse (Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (c));
    g.setColour (Col::panelEdge);
    g.drawEllipse (Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (c), 1.5f);

    // pointer
    const float pw = jmax (3.0f, bodyR * 0.11f);
    Path p;
    p.addRoundedRectangle (-pw * 0.5f, -bodyR * 0.88f, pw, bodyR * 0.42f, pw * 0.5f);
    g.setColour (s.isEnabled() ? Col::text : Col::textFaint);
    g.fillPath (p, AffineTransform::rotation (angle).translated (c.x, c.y));
}

void LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&,
                                        bool highlighted, bool down)
{
    using namespace juce;

    const auto r      = b.getLocalBounds().toFloat().reduced (1.0f);
    const bool on     = b.getToggleState();
    const auto accent = b.findColour (TextButton::buttonOnColourId);

    auto fill = on ? accent : Colour (0xff22262d);
    if (highlighted) fill = fill.brighter (on ? 0.12f : 0.18f);
    if (down)        fill = fill.darker (0.15f);
    if (! b.isEnabled()) fill = fill.withMultipliedAlpha (0.4f);

    g.setColour (fill);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (on ? accent.brighter (0.25f) : Col::panelEdge);
    g.drawRoundedRectangle (r, 6.0f, 1.2f);
}

juce::Font LookAndFeel::getTextButtonFont (juce::TextButton&, int buttonHeight)
{
    return font (juce::jlimit (11.0f, 15.0f, (float) buttonHeight * 0.45f), true);
}

juce::Font LookAndFeel::getLabelFont (juce::Label& l)
{
    if (dynamic_cast<juce::Slider*> (l.getParentComponent()) != nullptr)
        return font (16.0f, true);   // knob value read-out

    return font (14.0f);
}

juce::Font LookAndFeel::getComboBoxFont (juce::ComboBox&) { return font (15.0f, true); }
juce::Font LookAndFeel::getPopupMenuFont()                { return font (15.0f); }

void LookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool,
                                int, int, int, int, juce::ComboBox& box)
{
    using namespace juce;
    const auto r = Rectangle<float> (0.0f, 0.0f, (float) width, (float) height).reduced (0.5f);

    g.setColour (box.findColour (ComboBox::backgroundColourId));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (box.isMouseOver (true) ? Col::textFaint : box.findColour (ComboBox::outlineColourId));
    g.drawRoundedRectangle (r, 6.0f, 1.2f);

    const float ax = (float) width - 18.0f, ay = (float) height * 0.5f;
    Path arrow;
    arrow.addTriangle (ax - 5.0f, ay - 3.0f, ax + 5.0f, ay - 3.0f, ax, ay + 3.5f);
    g.setColour (box.findColour (ComboBox::arrowColourId));
    g.fillPath (arrow);
}

static juce::TextLayout layoutTip (const juce::String& text, juce::Colour colour)
{
    juce::AttributedString s;
    s.setJustification (juce::Justification::topLeft);
    s.append (text, font (13.5f), colour);

    juce::TextLayout tl;
    tl.createLayoutWithBalancedLineLengths (s, 340.0f);
    return tl;
}

juce::Rectangle<int> LookAndFeel::getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos,
                                                    juce::Rectangle<int> parentArea)
{
    const auto tl = layoutTip (tipText, juce::Colours::black);
    const int w = (int) (tl.getWidth() + 20.0f), h = (int) (tl.getHeight() + 14.0f);

    return juce::Rectangle<int> (screenPos.x > parentArea.getCentreX() ? screenPos.x - (w + 12) : screenPos.x + 24,
                                 screenPos.y > parentArea.getCentreY() ? screenPos.y - (h + 6)  : screenPos.y + 6,
                                 w, h).constrainedWithin (parentArea);
}

void LookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& text, int width, int height)
{
    const auto r = juce::Rectangle<float> ((float) width, (float) height);
    g.setColour (Col::well.withAlpha (0.97f));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (Col::panelEdge);
    g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);

    layoutTip (text, Col::text).draw (g, r.reduced (10.0f, 7.0f));
}
} // namespace monofix::ui
