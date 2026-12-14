#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Params.h"
#include "DSP.h"
#include "Analyzer.h"

class MonoFixAudioProcessor final : public juce::AudioProcessor
{
public:
    MonoFixAudioProcessor();
    ~MonoFixAudioProcessor() override = default;

    //==========================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }

    //==========================================================================
    bool hasEditor() const override                     { return true; }
    const juce::String getName() const override         { return "MonoFix"; }
    bool acceptsMidi() const override                   { return false; }
    bool producesMidi() const override                  { return false; }
    bool isMidiEffect() const override                  { return false; }
    double getTailLengthSeconds() const override        { return 0.0; }

    // Presets are handled inside the plugin UI (not as host programs), so a host
    // can never reset your settings by "selecting program 0" when a project loads.
    int getNumPrograms() override                       { return 1; }
    int getCurrentProgram() override                    { return 0; }
    void setCurrentProgram (int) override               {}
    const juce::String getProgramName (int) override    { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==========================================================================
    // Editor API (message thread)
    juce::AudioProcessorValueTreeState apvts;

    void applyPreset (int index);
    juce::String getPresetName() const;

    void editorOpened() noexcept { editorCount.fetch_add (1); }
    void editorClosed() noexcept { editorCount.fetch_sub (1); }
    void setAnalysisForced (bool shouldRun) noexcept { analysisForced.store (shouldRun); }  // tests

    int pullAnalysisFrames (monofix::AnalysisFrame* dest, int maxFrames) noexcept
    {
        return analyzer.pullFrames (dest, maxFrames);
    }

    struct AutoAlignResult { bool applied = false; juce::String message; };
    AutoAlignResult runAutoAlign();

private:
    juce::AudioProcessorEditor* createEditor() override;

    void updateTargets() noexcept;
    void updateFilterCoefficients (double freqHz) noexcept;
    void resetFilters() noexcept;
    bool isIdle() const noexcept;
    static int monitorConfig (int mode, int point, int slope) noexcept;
    void applyMonitorConfig (int config) noexcept;
    void setParam (const char* id, float plainValue);

    //==========================================================================
    juce::AudioParameterBool* bypassParam = nullptr;

    std::atomic<float>* pBypass   = nullptr;
    std::atomic<float>* pMbOn     = nullptr;
    std::atomic<float>* pMbFreq   = nullptr;
    std::atomic<float>* pMbSlope  = nullptr;
    std::atomic<float>* pWidth    = nullptr;
    std::atomic<float>* pCollapse = nullptr;
    std::atomic<float>* pPolL     = nullptr;
    std::atomic<float>* pPolR     = nullptr;
    std::atomic<float>* pAlign    = nullptr;
    std::atomic<float>* pMonitor  = nullptr;
    std::atomic<float>* pMonPoint = nullptr;

    double sr = 44100.0;

    // --- DSP state -----------------------------------------------------------
    monofix::dsp::FracDelay delayL, delayR;
    monofix::dsp::ButterworthHP<1> hp12;   // 12 dB/oct
    monofix::dsp::ButterworthHP<2> hp24;   // 24 dB/oct
    monofix::dsp::ButterworthHP<4> hp48;   // 48 dB/oct
    monofix::dsp::VariableButterworthLP monitorLP;
    double currentG = 0.0;

    monofix::dsp::Ramp wetRamp;          // 1 = processed, 0 = bypassed
    monofix::dsp::Ramp mbRamp;           // Mono Bass on/off
    monofix::dsp::Ramp logFreqRamp;      // cutoff, smoothed in the log domain
    monofix::dsp::Ramp slopeRamp[3];     // crossfade between the 3 filter orders
    monofix::dsp::Ramp sideGainRamp;     // width / collapse
    monofix::dsp::Ramp polLRamp, polRRamp;
    monofix::dsp::Ramp alignRamp;
    monofix::dsp::Ramp monGainRamp;      // fade used when switching monitor modes

    int  monCurrent = 0, monPending = 0;
    int  coeffCounter = 0;
    bool hpRunning = false;
    bool dspWasIdle = true;

    // --- analysis --------------------------------------------------------------
    monofix::Analyzer analyzer;
    std::atomic<int>  editorCount { 0 };
    std::atomic<bool> analysisForced { false };
    bool analysisWasOn = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MonoFixAudioProcessor)
};
