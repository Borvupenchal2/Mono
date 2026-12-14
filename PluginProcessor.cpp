#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "AutoAlign.h"

using namespace monofix;

//==============================================================================
MonoFixAudioProcessor::MonoFixAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "MonoFix", createParameterLayout())
{
    bypassParam = dynamic_cast<juce::AudioParameterBool*> (apvts.getParameter (ParamID::bypass));

    pBypass   = apvts.getRawParameterValue (ParamID::bypass);
    pMbOn     = apvts.getRawParameterValue (ParamID::mbOn);
    pMbFreq   = apvts.getRawParameterValue (ParamID::mbFreq);
    pMbSlope  = apvts.getRawParameterValue (ParamID::mbSlope);
    pWidth    = apvts.getRawParameterValue (ParamID::width);
    pCollapse = apvts.getRawParameterValue (ParamID::collapse);
    pPolL     = apvts.getRawParameterValue (ParamID::polL);
    pPolR     = apvts.getRawParameterValue (ParamID::polR);
    pAlign    = apvts.getRawParameterValue (ParamID::align);
    pMonitor  = apvts.getRawParameterValue (ParamID::monitor);
    pMonPoint = apvts.getRawParameterValue (ParamID::monPoint);

    apvts.state.setProperty ("presetName", "", nullptr);
    setLatencySamples (0);
}

bool MonoFixAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainInputChannelSet()  == juce::AudioChannelSet::stereo()
        && layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

//==============================================================================
void MonoFixAudioProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate > 0.0 ? sampleRate : 44100.0;

    const auto ms = [this] (double millis) { return (int) std::lround (sr * millis * 0.001); };
    wetRamp.setLength (ms (10));
    mbRamp.setLength (ms (20));
    logFreqRamp.setLength (ms (30));
    for (auto& r : slopeRamp) r.setLength (ms (20));
    sideGainRamp.setLength (ms (20));
    polLRamp.setLength (ms (10));
    polRRamp.setLength (ms (10));
    alignRamp.setLength (ms (60));
    monGainRamp.setLength (ms (6));

    // start directly on the current settings (no ramp after a reload)
    updateTargets();
    for (auto* r : { &wetRamp, &mbRamp, &logFreqRamp, &slopeRamp[0], &slopeRamp[1], &slopeRamp[2],
                     &sideGainRamp, &polLRamp, &polRRamp, &alignRamp })
        r->reset (r->target);

    monGainRamp.reset (1.0);
    monCurrent = monPending;

    updateFilterCoefficients (std::exp (logFreqRamp.current));
    applyMonitorConfig (monCurrent);

    delayL.reset();
    delayR.reset();
    resetFilters();
    hpRunning  = false;
    dspWasIdle = true;
    coeffCounter = 0;

    analyzer.prepare (sr);
    analysisWasOn = false;

    setLatencySamples (0);   // IIR only: zero latency, always
}

//==============================================================================
void MonoFixAudioProcessor::updateTargets() noexcept
{
    wetRamp.setTarget (pBypass->load() > 0.5f ? 0.0 : 1.0);
    mbRamp.setTarget  (pMbOn->load()   > 0.5f ? 1.0 : 0.0);
    logFreqRamp.setTarget (std::log ((double) juce::jlimit (freqMin, freqMax, pMbFreq->load())));

    const int slope = juce::jlimit (0, 2, (int) std::lround (pMbSlope->load()));
    for (int i = 0; i < 3; ++i)
        slopeRamp[i].setTarget (i == slope ? 1.0 : 0.0);

    const double width = juce::jlimit (0.0, 1.0, (double) pWidth->load() / 100.0);
    sideGainRamp.setTarget (pCollapse->load() > 0.5f ? 0.0 : width);

    polLRamp.setTarget (pPolL->load() > 0.5f ? -1.0 : 1.0);
    polRRamp.setTarget (pPolR->load() > 0.5f ? -1.0 : 1.0);
    alignRamp.setTarget ((double) juce::jlimit (-alignMax, alignMax, pAlign->load()));

    monPending = monitorConfig ((int) std::lround (pMonitor->load()),
                                (int) std::lround (pMonPoint->load()), slope);
}

int MonoFixAudioProcessor::monitorConfig (int mode, int point, int slope) noexcept
{
    if (mode <= monOff || mode > monSideLow)
        return 0;

    return mode * 100 + juce::jlimit (0, 1, point) * 10 + (mode == monSideLow ? slope : 0);
}

void MonoFixAudioProcessor::applyMonitorConfig (int config) noexcept
{
    if (config / 100 == monSideLow)
        monitorLP.configure (config % 10, currentG);

    monitorLP.reset();
}

void MonoFixAudioProcessor::updateFilterCoefficients (double freqHz) noexcept
{
    currentG = dsp::prewarp (freqHz, sr);
    hp12.setCutoff (currentG, dsp::bwQ2);
    hp24.setCutoff (currentG, dsp::bwQ4);
    hp48.setCutoff (currentG, dsp::bwQ8);

    if (monCurrent / 100 == monSideLow)
        monitorLP.configure (monCurrent % 10, currentG);
}

void MonoFixAudioProcessor::resetFilters() noexcept
{
    hp12.reset();
    hp24.reset();
    hp48.reset();
    monitorLP.reset();
}

bool MonoFixAudioProcessor::isIdle() const noexcept
{
    if (wetRamp.isAt (0.0))
        return true;   // fully bypassed

    return wetRamp.isAt (1.0)
        && mbRamp.isAt (0.0)
        && sideGainRamp.isAt (1.0)
        && polLRamp.isAt (1.0) && polRRamp.isAt (1.0)
        && alignRamp.isAt (0.0)
        && monCurrent == 0 && monPending == 0 && monGainRamp.isAt (1.0);
}

//==============================================================================
void MonoFixAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    for (auto ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);

    if (numSamples <= 0 || buffer.getNumChannels() < 2)
        return;

    float* const L = buffer.getWritePointer (0);
    float* const R = buffer.getWritePointer (1);

    updateTargets();

    const bool analysisOn = editorCount.load (std::memory_order_relaxed) > 0
                         || analysisForced.load (std::memory_order_relaxed);
    if (analysisOn && ! analysisWasOn)
        analyzer.reset();
    analysisWasOn = analysisOn;

    //--------------------------------------------------------------------------
    // Neutral settings or full bypass: the audio is not touched at all.
    if (isIdle())
    {
        for (int i = 0; i < numSamples; ++i)
        {
            delayL.push (L[i]);   // keep the alignment lines fed -> seamless restart
            delayR.push (R[i]);
        }

        if (analysisOn)
        {
            for (int i = 0; i < numSamples; ++i)
            {
                const float side = 0.5f * (L[i] - R[i]);
                analyzer.push (L[i], R[i], L[i], R[i], L[i], R[i], side, side);
            }
            analyzer.endBlock();
        }

        dspWasIdle = true;
        return;
    }

    if (dspWasIdle)
    {
        resetFilters();
        hpRunning  = false;
        dspWasIdle = false;
    }

    const bool needHP = ! mbRamp.isAt (0.0);
    if (needHP && ! hpRunning)
    {
        hp12.reset();
        hp24.reset();
        hp48.reset();
    }
    hpRunning = needHP;

    const bool monitorActive = monCurrent != 0 || monPending != 0 || ! monGainRamp.isAt (1.0);

    //--------------------------------------------------------------------------
    for (int i = 0; i < numSamples; ++i)
    {
        const double xL = L[i];
        const double xR = R[i];

        if (logFreqRamp.isActive())
        {
            const double lf = logFreqRamp.next();
            if (((++coeffCounter) & 15) == 0 || ! logFreqRamp.isActive())
                updateFilterCoefficients (std::exp (lf));
        }

        // 1) L/R alignment: polarity + fractional delay of ONE channel
        delayL.push (xL);
        delayR.push (xR);
        const double a  = alignRamp.next();
        const double aL = (a < 0.0 ? delayL.read (-a) : xL) * polLRamp.next();
        const double aR = (a > 0.0 ? delayR.read ( a) : xR) * polRRamp.next();

        // 2) Mid / Side
        const double M = 0.5 * (aL + aR);
        const double S = 0.5 * (aL - aR);

        // 3) Mono Bass: high-pass on the SIDE only (Mid is never filtered)
        double Smb = S;
        const double mbw = mbRamp.next();
        if (hpRunning)
        {
            const double w12 = slopeRamp[0].next();
            const double w24 = slopeRamp[1].next();
            const double w48 = slopeRamp[2].next();
            const double h = w12 * hp12.process (S) + w24 * hp24.process (S) + w48 * hp48.process (S);
            Smb = S + mbw * (h - S);
        }

        // 4) Width (attenuation only, never > 100 %)
        const double Sout = Smb * sideGainRamp.next();

        const double oL = M + Sout;
        const double oR = M - Sout;
        double yL = oL, yR = oR;

        // 5) Monitoring (solo Mid / Side / Side under the cutoff, pre or post)
        if (monitorActive)
        {
            if (monPending != monCurrent)
            {
                if (monGainRamp.target != 0.0)
                    monGainRamp.setTarget (0.0);
                else if (monGainRamp.isAt (0.0))
                {
                    monCurrent = monPending;
                    applyMonitorConfig (monCurrent);
                    monGainRamp.setTarget (1.0);
                }
            }

            const double g = monGainRamp.next();
            const int mode = monCurrent / 100;

            if (mode != monOff)
            {
                const bool pre = ((monCurrent / 10) % 10) == monPre;
                double v;

                if (mode == monMid)
                {
                    v = pre ? 0.5 * (xL + xR) : M;
                }
                else
                {
                    const double s = pre ? 0.5 * (xL - xR) : Sout;
                    v = (mode == monSide) ? s : monitorLP.process (s);
                }

                yL = yR = v;   // solos are played in mono on both speakers
            }

            yL *= g;
            yR *= g;
        }

        // 6) Bypass crossfade (dry = untouched input)
        const double wet = wetRamp.next();
        if (wet < 1.0)
        {
            yL = xL + wet * (yL - xL);
            yR = xR + wet * (yR - xR);
        }

        L[i] = (float) yL;
        R[i] = (float) yR;

        if (analysisOn)
        {
            const double cL = wet < 1.0 ? xL + wet * (oL - xL) : oL;
            const double cR = wet < 1.0 ? xR + wet * (oR - xR) : oR;
            analyzer.push ((float) xL, (float) xR, (float) cL, (float) cR,
                           L[i], R[i], (float) S, (float) Smb);
        }
    }

    if (analysisOn)
        analyzer.endBlock();
}

//==============================================================================
void MonoFixAudioProcessor::setParam (const char* id, float plainValue)
{
    if (auto* p = apvts.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (plainValue));
        p->endChangeGesture();
    }
}

void MonoFixAudioProcessor::applyPreset (int index)
{
    const auto& presets = getPresets();
    if (! juce::isPositiveAndBelow (index, (int) presets.size()))
        return;

    const auto& p = presets[(size_t) index];
    setParam (ParamID::mbOn,     p.mbOn ? 1.0f : 0.0f);
    setParam (ParamID::mbFreq,   p.freq);
    setParam (ParamID::mbSlope,  (float) p.slope);
    setParam (ParamID::width,    p.width);
    setParam (ParamID::collapse, p.collapse ? 1.0f : 0.0f);
    setParam (ParamID::monitor,  (float) monOff);

    if (p.resetAlignment)
    {
        setParam (ParamID::polL,     0.0f);
        setParam (ParamID::polR,     0.0f);
        setParam (ParamID::align,    0.0f);
        setParam (ParamID::monPoint, (float) monPre);
    }

    apvts.state.setProperty ("presetName", utf8 (p.name), nullptr);
}

juce::String MonoFixAudioProcessor::getPresetName() const
{
    return apvts.state.getProperty ("presetName").toString();
}

MonoFixAudioProcessor::AutoAlignResult MonoFixAudioProcessor::runAutoAlign()
{
    std::vector<float> l, r;
    double rate = sr;

    if (! analyzer.copyLowBandHistory (l, r, (int) (sr * 1.0), rate))
        return { false, utf8 ("Pas encore de signal analysé : lance la lecture puis clique AUTO.") };

    const auto est = estimateAlignment (l.data(), r.data(), (int) l.size(), rate, (int) alignMax);

    if (! est.valid)
        return { false, est.reason };

    setParam (ParamID::align, (float) est.alignSamples);
    setParam (ParamID::polL,  est.invert &&   est.invertLeft ? 1.0f : 0.0f);
    setParam (ParamID::polR,  est.invert && ! est.invertLeft ? 1.0f : 0.0f);

    juce::String what;
    if (est.alignSamples == 0.0)
        what = utf8 ("déjà aligné, aucun délai");
    else
        what = juce::String (est.alignSamples > 0.0 ? "R" : "L") + utf8 (" retardé de ")
             + juce::String (std::abs (est.alignSamples), 1) + " smp";

    if (est.invert)
        what += est.invertLeft ? utf8 (" + polarité L inversée") : utf8 (" + polarité R inversée");

    const auto fmt = [] (double v) { return (v >= 0.0 ? "+" : "") + juce::String (v, 2); };

    return { true, "AUTO : " + what + utf8 ("  ·  corrélation basses ")
                   + fmt (est.corrBefore) + utf8 (" → ") + fmt (est.corrAfter) };
}

//==============================================================================
void MonoFixAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    const auto state = apvts.copyState();
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void MonoFixAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* MonoFixAudioProcessor::createEditor()
{
    return new MonoFixAudioProcessorEditor (*this);
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MonoFixAudioProcessor();
}
