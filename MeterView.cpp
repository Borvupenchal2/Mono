#include "MeterView.h"
#include "Params.h"
#include "Theme.h"

namespace monofix::ui
{
MeterView::MeterView()
{
    setTooltip (utf8 ("IN / OUT : barre = RMS, trait = crête, repère jaune = crête maintenue.\n"
                    "SIDE RETIRÉ : niveau RMS de ce que le Mono Bass enlève du canal Side, "
                    "et de combien l'énergie totale du Side baisse."));
}

void MeterView::update (const DisplayModel& m, bool monoBassOn)
{
    for (int ch = 0; ch < 2; ++ch)
    {
        in[ch]  = { m.inRmsDb[ch],  m.inPeakDb[ch],  m.inHoldDb[ch] };
        out[ch] = { m.outRmsDb[ch], m.outPeakDb[ch], m.outHoldDb[ch] };
    }
    removed = { m.removedRmsDb, m.removedPeakDb, -100.0f };
    sideReduction = m.sideReductionDb;
    sideValid = m.sideValid;
    mbOn = monoBassOn;
    repaint();
}

float MeterView::dbToY (float db, juce::Rectangle<float> area) const
{
    const float t = (juce::jlimit (minDb, maxDb, db) - minDb) / (maxDb - minDb);
    return area.getBottom() - t * area.getHeight();
}

void MeterView::drawBar (juce::Graphics& g, juce::Rectangle<float> r, const Bar& bar, juce::Colour solid) const
{
    using namespace juce;

    g.setColour (Col::well);
    g.fillRoundedRectangle (r.expanded (1.0f), 3.0f);

    if (bar.rms > minDb)
    {
        const float y = dbToY (bar.rms, r);
        if (solid.isTransparent())
        {
            ColourGradient grad (Col::good, 0.0f, r.getBottom(), Col::bad, 0.0f, dbToY (0.0f, r), false);
            grad.addColour ((double) ((-12.0f - minDb) / (0.0f - minDb)), Col::good);
            grad.addColour ((double) ((-4.0f - minDb) / (0.0f - minDb)), Col::warn);
            g.setGradientFill (grad);
        }
        else
        {
            g.setColour (solid);
        }
        g.fillRect (r.withTop (y));
    }

    if (bar.peak > minDb)
    {
        g.setColour (Col::text.withAlpha (0.9f));
        g.fillRect (r.getX(), dbToY (bar.peak, r) - 1.0f, r.getWidth(), 2.0f);
    }

    if (bar.hold > minDb)
    {
        g.setColour (bar.hold > 0.0f ? Col::bad : Col::warn);
        g.fillRect (r.getX(), dbToY (bar.hold, r) - 1.0f, r.getWidth(), 2.0f);
    }
}

void MeterView::paint (juce::Graphics& g)
{
    using namespace juce;
    const auto b = getLocalBounds().toFloat();

    g.setColour (Col::panel);
    g.fillRoundedRectangle (b, 10.0f);
    g.setColour (Col::panelEdge);
    g.drawRoundedRectangle (b.reduced (0.5f), 10.0f, 1.0f);

    g.setColour (Col::textDim);
    g.setFont (font (14.0f, true));
    g.drawText ("NIVEAUX", Rectangle<float> (16.0f, 10.0f, 200.0f, 20.0f), Justification::centredLeft);

    const float top = 66.0f, bottom = b.getBottom() - 74.0f;
    const auto meterArea = [&] (float x, float w) { return Rectangle<float> (x, top, w, bottom - top); };

    // scale
    g.setFont (font (11.0f));
    const float ticks[] = { 6.0f, 0.0f, -6.0f, -12.0f, -24.0f, -36.0f, -48.0f, -60.0f };
    for (float t : ticks)
    {
        const float y = dbToY (t, meterArea (0.0f, 1.0f));
        g.setColour (t == 0.0f ? Col::textDim : Col::textFaint);
        g.drawText ((t > 0.0f ? "+" : (t < 0.0f ? utf8 ("−") : String())) + String (std::abs ((int) t)),
                    Rectangle<float> (4.0f, y - 7.0f, 28.0f, 14.0f), Justification::centredRight);
        g.setColour (Col::grid.withAlpha (0.5f));
        g.drawHorizontalLine ((int) std::round (y), 36.0f, 146.0f);
    }

    // IN / OUT groups
    const float barW = 18.0f, gap = 4.0f;
    const float groupX[2] = { 42.0f, 100.0f };
    const char* groupName[2] = { "IN", "OUT" };
    const Bar*  groupBars[2] = { in, out };

    for (int gi = 0; gi < 2; ++gi)
    {
        const float x = groupX[gi];
        const float gw = barW * 2.0f + gap;

        g.setColour (Col::textDim);
        g.setFont (font (12.5f, true));
        g.drawText (groupName[gi], Rectangle<float> (x - 6.0f, top - 34.0f, gw + 12.0f, 14.0f), Justification::centred);
        g.setFont (font (10.5f));
        g.setColour (Col::textFaint);
        g.drawText ("L", Rectangle<float> (x, top - 18.0f, barW, 12.0f), Justification::centred);
        g.drawText ("R", Rectangle<float> (x + barW + gap, top - 18.0f, barW, 12.0f), Justification::centred);

        for (int ch = 0; ch < 2; ++ch)
            drawBar (g, meterArea (x + (float) ch * (barW + gap), barW), groupBars[gi][ch], Colours::transparentBlack);

        // read-outs: held peak (max L/R) + RMS (max L/R)
        const float pk  = jmax (groupBars[gi][0].hold, groupBars[gi][1].hold);
        const float rms = jmax (groupBars[gi][0].rms,  groupBars[gi][1].rms);
        const auto txt = [] (float db) { return db <= -99.0f ? String (utf8 ("−∞")) : (db < 0.0f ? utf8 ("−") : String (db >= 0.05f ? "+" : "")) + String (std::abs (db), 1); };

        g.setFont (font (15.0f, true));
        g.setColour (pk > 0.0f ? Col::bad : Col::text);
        g.drawText (txt (pk), Rectangle<float> (x - 10.0f, bottom + 8.0f, gw + 20.0f, 18.0f), Justification::centred);
        g.setFont (font (11.0f));
        g.setColour (Col::textDim);
        g.drawText ("pk", Rectangle<float> (x - 10.0f, bottom + 25.0f, gw + 20.0f, 12.0f), Justification::centred);
        g.setFont (font (12.5f, true));
        g.setColour (Col::textDim);
        g.drawText (txt (rms), Rectangle<float> (x - 10.0f, bottom + 40.0f, gw + 20.0f, 16.0f), Justification::centred);
        g.setFont (font (11.0f));
        g.drawText ("rms", Rectangle<float> (x - 10.0f, bottom + 55.0f, gw + 20.0f, 12.0f), Justification::centred);
    }

    // SIDE removed by the Mono Bass
    {
        const float x = 168.0f, w = 24.0f;
        const float dim = mbOn ? 1.0f : 0.4f;

        g.setColour (Col::mono.withMultipliedAlpha (dim));
        g.setFont (font (12.5f, true));
        g.drawText (utf8 ("SIDE RETIRÉ"), Rectangle<float> (x - 8.0f, top - 34.0f, b.getRight() - x, 14.0f), Justification::centredLeft);
        g.setFont (font (10.5f));
        g.setColour (Col::textFaint);
        g.drawText ("par le Mono Bass", Rectangle<float> (x - 8.0f, top - 18.0f, b.getRight() - x, 12.0f), Justification::centredLeft);

        drawBar (g, meterArea (x, w), removed, Col::mono.withMultipliedAlpha (0.85f * dim));

        const float tx = x + w + 10.0f, tw = b.getRight() - tx - 8.0f;
        const float midY = (top + bottom) * 0.5f;

        g.setColour (Col::text.withMultipliedAlpha (dim));
        g.setFont (font (20.0f, true));
        const String lvl = removed.rms <= -99.0f ? String (utf8 ("−∞")) : utf8 ("−") + String (std::abs (removed.rms), 1);
        g.drawText (lvl, Rectangle<float> (tx, midY - 52.0f, tw, 24.0f), Justification::centredLeft);
        g.setFont (font (11.0f));
        g.setColour (Col::textDim);
        g.drawText ("dBFS rms", Rectangle<float> (tx, midY - 28.0f, tw, 14.0f), Justification::centredLeft);
        g.drawText (utf8 ("retiré"), Rectangle<float> (tx, midY - 15.0f, tw, 14.0f), Justification::centredLeft);

        g.setColour ((sideValid && mbOn ? Col::mono : Col::textFaint));
        g.setFont (font (20.0f, true));
        g.drawText (sideValid ? (sideReduction < -0.05f ? utf8 ("−") : String()) + String (std::abs (sideReduction), 1) : String (utf8 ("—")),
                    Rectangle<float> (tx, midY + 6.0f, tw, 24.0f), Justification::centredLeft);
        g.setFont (font (11.0f));
        g.setColour (Col::textDim);
        g.drawText ("dB de Side", Rectangle<float> (tx, midY + 30.0f, tw, 14.0f), Justification::centredLeft);
        g.drawText ("en moins", Rectangle<float> (tx, midY + 43.0f, tw, 14.0f), Justification::centredLeft);

        if (! mbOn)
        {
            g.setColour (Col::textFaint);
            g.setFont (font (11.5f, true));
            g.drawText ("Mono Bass OFF", Rectangle<float> (x - 8.0f, bottom + 8.0f, b.getRight() - x, 16.0f), Justification::centredLeft);
        }
    }
}
} // namespace monofix::ui
