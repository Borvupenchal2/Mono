#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "DisplayModel.h"

namespace monofix::ui
{
/** IN / OUT peak + RMS meters and the "side removed by Mono Bass" meter. */
class MeterView final : public juce::Component,
                             public juce::SettableTooltipClient
{
public:
    MeterView();

    void update (const DisplayModel& model, bool monoBassOn);
    void paint (juce::Graphics&) override;

private:
    struct Bar { float rms = -100.0f, peak = -100.0f, hold = -100.0f; };

    float dbToY (float db, juce::Rectangle<float> area) const;
    void drawBar (juce::Graphics&, juce::Rectangle<float> area, const Bar&, juce::Colour) const;

    Bar in[2], out[2], removed;
    float sideReduction = 0.0f;
    bool  sideValid = false, mbOn = true;

    static constexpr float minDb = -60.0f, maxDb = 6.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MeterView)
};
} // namespace monofix::ui
