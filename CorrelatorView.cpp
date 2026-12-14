#include "CorrelatorView.h"
#include "Params.h"
#include "Theme.h"

namespace monofix::ui
{
static constexpr float kGlobalGap = 0.45f;   // gap (in columns) before the GLOBAL column
static constexpr double kMessageSeconds = 8.0;

static const char* const kBandNames[kNumCorr] = { "20–40", "40–63", "63–100", "100–160", "160–250",
                                                  "250–630", "630–2.5k", "2.5k–20k", "GLOBAL" };

CorrelatorView::CorrelatorView (juce::AudioProcessorValueTreeState& state)
    : freqAttachment (*state.getParameter (ParamID::mbFreq),
                      [this] (float v) { cutoff = v; repaint(); }, nullptr)
{
    freqAttachment.sendInitialUpdate();
    setTooltip (utf8 ("Corrélation L/R par bande.  +1 = mono parfait, 0 = décorrélé, < 0 = opposition de phase "
                    "(ça s'annule en mono).\nBarre = SORTIE, trait blanc = ENTRÉE.\n"
                    "La ligne cyan = fréquence du Mono Bass : glisse-la (double-clic = 120 Hz)."));
}

void CorrelatorView::update (const DisplayModel& m, bool monoBassOn)
{
    std::copy (std::begin (m.corrIn),    std::end (m.corrIn),    std::begin (corrIn));
    std::copy (std::begin (m.corrOut),   std::end (m.corrOut),   std::begin (corrOut));
    std::copy (std::begin (m.activeIn),  std::end (m.activeIn),  std::begin (activeIn));
    std::copy (std::begin (m.activeOut), std::end (m.activeOut), std::begin (activeOut));
    mbOn = monoBassOn;

    if (message.isNotEmpty() && juce::Time::getMillisecondCounterHiRes() * 0.001 - messageStart > kMessageSeconds)
        message.clear();

    repaint();
}

void CorrelatorView::showMessage (const juce::String& text, juce::Colour colour)
{
    message = text;
    messageColour = colour;
    messageStart = juce::Time::getMillisecondCounterHiRes() * 0.001;
    repaint();
}

void CorrelatorView::resized()
{
    const auto b = getLocalBounds().toFloat();
    plot = juce::Rectangle<float> (b.getX() + 46.0f, b.getY() + 66.0f,
                                   b.getWidth() - 46.0f - 16.0f, b.getHeight() - 66.0f - 66.0f);
    colW = plot.getWidth() / ((float) kNumBands + kGlobalGap + 1.0f);
}

//==============================================================================
float CorrelatorView::columnX (int column) const
{
    return plot.getX() + colW * ((float) column + (column >= kNumBands ? kGlobalGap : 0.0f));
}

float CorrelatorView::valueToY (float v) const
{
    return plot.getCentreY() - juce::jlimit (-1.0f, 1.0f, v) * plot.getHeight() * 0.5f;
}

float CorrelatorView::freqToX (float f) const
{
    f = juce::jlimit (kBandEdges[0], kBandEdges[kNumBands], f);

    for (int i = 0; i < kNumBands; ++i)
        if (f <= kBandEdges[i + 1])
            return plot.getX() + colW * ((float) i + std::log (f / kBandEdges[i]) / std::log (kBandEdges[i + 1] / kBandEdges[i]));

    return columnX (kNumBands);
}

float CorrelatorView::xToFreq (float x) const
{
    const float u = (x - plot.getX()) / colW;
    const int   i = juce::jlimit (0, kNumBands - 1, (int) std::floor (u));
    const float t = juce::jlimit (0.0f, 1.0f, u - (float) i);
    return kBandEdges[i] * std::pow (kBandEdges[i + 1] / kBandEdges[i], t);
}

juce::Rectangle<float> CorrelatorView::handleRect() const
{
    return { freqToX (cutoff) - 40.0f, plot.getY() - 30.0f, 80.0f, 22.0f };
}

bool CorrelatorView::hitsCutoff (juce::Point<float> p) const
{
    const float xc = freqToX (cutoff);
    return handleRect().expanded (2.0f).contains (p)
        || (std::abs (p.x - xc) <= 9.0f && p.y >= plot.getY() - 8.0f && p.y <= plot.getBottom());
}

//==============================================================================
void CorrelatorView::paint (juce::Graphics& g)
{
    using namespace juce;
    const auto b = getLocalBounds().toFloat();

    g.setColour (Col::panel);
    g.fillRoundedRectangle (b, 10.0f);
    g.setColour (Col::panelEdge);
    g.drawRoundedRectangle (b.reduced (0.5f), 10.0f, 1.0f);

    // --- title + legend -------------------------------------------------------
    g.setColour (Col::textDim);
    g.setFont (font (14.0f, true));
    g.drawText (utf8 ("CORRÉLATION STÉRÉO PAR BANDE"), Rectangle<float> (16.0f, 10.0f, 360.0f, 20.0f), Justification::centredLeft);

    {
        float lx = b.getRight() - 196.0f;
        const float ly = 14.0f;
        g.setColour (Col::good);
        g.fillRoundedRectangle (lx, ly, 10.0f, 12.0f, 2.0f);
        g.setColour (Col::textDim);
        g.setFont (font (12.5f, true));
        g.drawText ("SORTIE", Rectangle<float> (lx + 15.0f, ly - 3.0f, 70.0f, 18.0f), Justification::centredLeft);
        lx += 86.0f;
        g.setColour (Col::text);
        g.fillRect (lx, ly + 5.0f, 16.0f, 2.5f);
        g.setColour (Col::textDim);
        g.drawText (utf8 ("ENTRÉE"), Rectangle<float> (lx + 21.0f, ly - 3.0f, 80.0f, 18.0f), Justification::centredLeft);
    }

    // --- plot background ---------------------------------------------------------
    const auto bandsArea = plot.withRight (columnX (kNumBands - 1) + colW);
    const auto globalArea = Rectangle<float> (columnX (kNumBands), plot.getY(), colW, plot.getHeight());

    g.setColour (Col::well);
    g.fillRoundedRectangle (bandsArea.expanded (2.0f, 2.0f), 4.0f);
    g.fillRoundedRectangle (globalArea.expanded (2.0f, 2.0f), 4.0f);

    // negative half = danger zone
    g.setColour (Col::bad.withAlpha (0.06f));
    g.fillRect (bandsArea.withTop (valueToY (0.0f)));
    g.fillRect (globalArea.withTop (valueToY (0.0f)));

    // Mono Bass zone
    const float xc = freqToX (cutoff);
    if (mbOn)
    {
        g.setColour (Col::mono.withAlpha (0.10f));
        g.fillRect (bandsArea.withRight (xc));
    }

    // horizontal grid + scale
    g.setFont (font (12.0f));
    const float gridValues[] = { 1.0f, 0.5f, 0.0f, -0.5f, -1.0f };
    const char* gridLabels[] = { "+1", "+.5", "0", "−.5", "−1" };
    for (int i = 0; i < 5; ++i)
    {
        const float y = valueToY (gridValues[i]);
        g.setColour (gridValues[i] == 0.0f ? Col::textFaint : Col::grid);
        g.drawHorizontalLine ((int) std::round (y), bandsArea.getX(), bandsArea.getRight());
        g.drawHorizontalLine ((int) std::round (y), globalArea.getX(), globalArea.getRight());
        g.setColour (Col::textFaint);
        g.drawText (utf8 (gridLabels[i]), Rectangle<float> (b.getX() + 6.0f, y - 8.0f, 34.0f, 16.0f), Justification::centredRight);
    }

    // column separators
    g.setColour (Col::grid.withAlpha (0.55f));
    for (int c = 1; c < kNumBands; ++c)
        g.drawVerticalLine ((int) std::round (columnX (c)), plot.getY(), plot.getBottom());

    // --- bars -----------------------------------------------------------------------
    const float zeroY = valueToY (0.0f);
    for (int c = 0; c < kNumCorr; ++c)
    {
        const float cx = columnX (c) + colW * 0.5f;
        const float bw = colW * 0.44f;

        if (activeOut[c])
        {
            const float v = corrOut[c];
            const float y = valueToY (v);
            auto bar = Rectangle<float> (cx - bw * 0.5f, std::min (y, zeroY), bw, std::max (2.0f, std::abs (y - zeroY)));
            const auto col = correlationColour (v);
            g.setGradientFill (ColourGradient (col, cx, std::min (y, zeroY), col.withMultipliedBrightness (0.55f), cx, zeroY, false));
            g.fillRoundedRectangle (bar, 2.5f);
        }
        else
        {
            g.setColour (Col::textFaint);
            g.fillRect (cx - bw * 0.5f, zeroY - 1.0f, bw, 2.0f);
        }

        if (activeIn[c])
        {
            const float yi = valueToY (corrIn[c]);
            const float tw = colW * 0.74f;
            g.setColour (Colours::black.withAlpha (0.6f));
            g.fillRect (cx - tw * 0.5f, yi - 2.0f, tw, 4.5f);
            g.setColour (Col::text);
            g.fillRect (cx - tw * 0.5f, yi - 1.25f, tw, 2.5f);
        }
    }

    // --- cutoff line + handle ---------------------------------------------------------
    {
        const auto lineCol = mbOn ? Col::mono : Col::textFaint;
        g.setColour (lineCol.withAlpha (hover || dragging ? 1.0f : 0.9f));

        if (mbOn)
            g.fillRect (xc - 1.0f, plot.getY() - 8.0f, 2.0f, plot.getHeight() + 8.0f);
        else
        {
            const float dashes[] = { 5.0f, 4.0f };
            g.drawDashedLine (Line<float> (xc, plot.getY() - 8.0f, xc, plot.getBottom()), dashes, 2, 1.5f);
        }

        const auto h = handleRect();
        g.setColour (mbOn ? Col::mono : Col::grid);
        g.fillRoundedRectangle (h, 5.0f);
        Path tri;
        tri.addTriangle (xc - 5.0f, h.getBottom(), xc + 5.0f, h.getBottom(), xc, h.getBottom() + 6.0f);
        g.fillPath (tri);

        g.setColour (mbOn ? Col::bg : Col::textDim);
        g.setFont (font (13.0f, true));
        g.drawText (mbOn ? String (roundToInt (cutoff)) + " Hz" : "OFF " + String (roundToInt (cutoff)),
                    h, Justification::centred);

        // "MONO" tag on the left of the handle (above the plot, never over the bars)
        if (h.getX() - bandsArea.getX() > 70.0f)
        {
            g.setColour (mbOn ? Col::mono : Col::textFaint);
            g.setFont (font (12.5f, true));
            g.drawText (mbOn ? utf8 ("◄ MONO") : utf8 ("◄ (mono off)"),
                        Rectangle<float> (h.getX() - 110.0f, h.getY(), 104.0f, h.getHeight()), Justification::centredRight);
        }
    }

    // --- per-column read-outs ---------------------------------------------------------
    for (int c = 0; c < kNumCorr; ++c)
    {
        const auto col = Rectangle<float> (columnX (c) - 4.0f, plot.getBottom() + 6.0f, colW + 8.0f, 56.0f);

        g.setFont (font (14.0f, true));
        if (activeOut[c])
        {
            g.setColour (correlationColour (corrOut[c]));
            g.drawText ((corrOut[c] >= 0.0f ? "+" : utf8 ("−")) + String (std::abs (corrOut[c]), 2),
                        col.withHeight (18.0f), Justification::centred);
        }
        else
        {
            g.setColour (Col::textFaint);
            g.drawText (utf8 ("—"), col.withHeight (18.0f), Justification::centred);
        }

        g.setFont (font (11.5f));
        g.setColour (Col::textDim);
        if (activeIn[c])
            g.drawText ("in " + String (corrIn[c] >= 0.0f ? "+" : utf8 ("−")) + String (std::abs (corrIn[c]), 2),
                        col.withY (col.getY() + 18.0f).withHeight (16.0f), Justification::centred);

        g.setFont (font (12.0f, c == kNumBands));
        g.setColour (c == kNumBands ? Col::text : Col::textDim);
        g.drawText (utf8 (kBandNames[c]), col.withY (col.getY() + 35.0f).withHeight (16.0f), Justification::centred);
    }

    // --- AUTO result message --------------------------------------------------------------
    if (message.isNotEmpty())
    {
        const double age = Time::getMillisecondCounterHiRes() * 0.001 - messageStart;
        const float alpha = (float) jlimit (0.0, 1.0, (kMessageSeconds - age) / 1.5);

        g.setFont (font (13.5f, true));
        const float tw = jmin (bandsArea.getWidth() - 20.0f,
                               stringWidth (g.getCurrentFont(), message) + 28.0f);
        const auto box = Rectangle<float> (tw, 30.0f).withCentre ({ bandsArea.getCentreX(), plot.getY() + 30.0f });

        g.setColour (Col::well.withAlpha (0.94f * alpha));
        g.fillRoundedRectangle (box, 6.0f);
        g.setColour (messageColour.withAlpha (alpha));
        g.drawRoundedRectangle (box, 6.0f, 1.5f);
        g.drawFittedText (message, box.reduced (10.0f, 2.0f).toNearestInt(), Justification::centred, 2, 0.8f);
    }
}

//==============================================================================
void CorrelatorView::mouseMove (const juce::MouseEvent& e)
{
    const bool h = hitsCutoff (e.position);
    if (h != hover)
    {
        hover = h;
        setMouseCursor (h ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void CorrelatorView::mouseExit (const juce::MouseEvent&)
{
    if (hover && ! dragging)
    {
        hover = false;
        setMouseCursor (juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void CorrelatorView::mouseDown (const juce::MouseEvent& e)
{
    if (! hitsCutoff (e.position))
        return;

    dragging = true;
    dragOffset = e.position.x - freqToX (cutoff);
    freqAttachment.beginGesture();
}

void CorrelatorView::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging)
        return;

    const float f = juce::jlimit (freqMin, freqMax, xToFreq (e.position.x - dragOffset));
    freqAttachment.setValueAsPartOfGesture (std::round (f));
}

void CorrelatorView::mouseUp (const juce::MouseEvent&)
{
    if (dragging)
    {
        freqAttachment.endGesture();
        dragging = false;
        repaint();
    }
}

void CorrelatorView::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (dragging)
        freqAttachment.setValueAsPartOfGesture (freqDefault);
    else if (hitsCutoff (e.position))
        freqAttachment.setValueAsCompleteGesture (freqDefault);
}
} // namespace monofix::ui
