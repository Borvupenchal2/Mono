#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "DisplayModel.h"

namespace monofix::ui
{
/** Multiband phase-correlation display. The Mono Bass cutoff is drawn on the
    same frequency axis (and can be dragged), so the effect of the correction is
    visible live: every band left of the line must climb to +1 at the output.  */
class CorrelatorView final : public juce::Component,
                             public juce::SettableTooltipClient
{
public:
    explicit CorrelatorView (juce::AudioProcessorValueTreeState& state);

    void update (const DisplayModel& model, bool monoBassOn);
    void showMessage (const juce::String& text, juce::Colour colour);

    void paint (juce::Graphics&) override;
    void resized() override;

    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    float freqToX (float freq) const;
    float xToFreq (float x) const;
    float valueToY (float v) const;
    float columnX (int column) const;
    juce::Rectangle<float> handleRect() const;
    bool hitsCutoff (juce::Point<float> p) const;

    juce::ParameterAttachment freqAttachment;

    float cutoff = 120.0f;
    bool  mbOn = true;
    float corrIn[kNumCorr] {}, corrOut[kNumCorr] {};
    bool  activeIn[kNumCorr] {}, activeOut[kNumCorr] {};

    juce::Rectangle<float> plot;
    float colW = 10.0f;
    bool  dragging = false, hover = false;
    float dragOffset = 0.0f;

    juce::String message;
    juce::Colour messageColour;
    double messageStart = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CorrelatorView)
};
} // namespace monofix::ui
