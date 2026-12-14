#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "Theme.h"
#include "CorrelatorView.h"
#include "MeterView.h"
#include "SegmentedChoice.h"
#include "DisplayModel.h"

class MonoFixAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                          private juce::Timer
{
public:
    explicit MonoFixAudioProcessorEditor (MonoFixAudioProcessor&);
    ~MonoFixAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    /** Pulls the analysis frames from the processor and refreshes the displays. */
    void refreshDisplays();

    static constexpr int baseWidth = 980, baseHeight = 620;

private:
    void timerCallback() override { refreshDisplays(); }

    void setupKnob (juce::Slider&, juce::Colour accent, const juce::String& tip,
                    double doubleClickValue, bool bipolar);
    void setupToggle (juce::TextButton&, juce::Colour accent, const juce::String& tip);
    void showPresetName();
    void paintContent (juce::Graphics&);

    struct Panel final : public juce::Component
    {
        std::function<void (juce::Graphics&)> onPaint;
        void paint (juce::Graphics& g) override { if (onPaint) onPaint (g); }
    };

    MonoFixAudioProcessor& proc;
    monofix::ui::LookAndFeel lnf;
    Panel content;   // everything is laid out at 980 x 620, then scaled

    juce::ComboBox presetBox;
    juce::TextButton bypassButton { "BYPASS" };

    monofix::ui::CorrelatorView correlator;
    monofix::ui::MeterView meters;

    juce::TextButton mbOnButton { "ON" };
    juce::Slider freqKnob;
    std::unique_ptr<monofix::ui::SegmentedChoice> slopeChoice;

    juce::Slider widthKnob;
    juce::TextButton collapseButton { "MONO TOTAL" };

    juce::TextButton polLButton, polRButton, autoButton { "AUTO" };
    juce::Slider alignKnob;

    std::unique_ptr<monofix::ui::SegmentedChoice> monitorChoice, pointChoice;

    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::unique_ptr<SliderAtt> freqAtt, widthAtt, alignAtt;
    std::unique_ptr<ButtonAtt> bypassAtt, mbOnAtt, collapseAtt, polLAtt, polRAtt;

    monofix::DisplayModel model;
    std::vector<monofix::AnalysisFrame> frameBuffer;
    double lastTick = 0.0, lastFrameTime = 0.0;
    int  lastMonitor = -1;
    bool lastBypass = false;

    juce::TooltipWindow tooltipWindow { this, 700 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MonoFixAudioProcessorEditor)
};
