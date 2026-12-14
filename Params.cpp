#include "Params.h"

namespace monofix
{
juce::String alignToText (float samples)
{
    if (std::abs (samples) < 0.05f)
        return "0 smp";

    // Positive value = the RIGHT channel is delayed, negative = the LEFT channel is delayed.
    return (samples > 0.0f ? "R +" : "L +") + juce::String (std::abs (samples), 1) + " smp";
}

float alignFromText (const juce::String& text)
{
    const auto t = text.trim().toUpperCase();
    const float v = std::abs (t.retainCharacters ("0123456789.,").replaceCharacter (',', '.').getFloatValue());

    if (t.startsWith ("L")) return -v;
    if (t.startsWith ("R")) return  v;
    return t.getFloatValue();
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamID::bypass, 1 }, "Bypass", false));

    //--- Mono Bass -------------------------------------------------------------
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamID::mbOn, 1 }, "Mono Bass", true));

    NormalisableRange<float> freqRange (
        freqMin, freqMax,
        [] (float start, float end, float t)  { return start * std::pow (end / start, t); },
        [] (float start, float end, float v)  { return std::log (v / start) / std::log (end / start); },
        [] (float start, float end, float v)  { return jlimit (start, end, std::round (v)); });

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { ParamID::mbFreq, 1 }, "Mono Bass Freq", freqRange, freqDefault,
        AudioParameterFloatAttributes()
            .withLabel ("Hz")
            .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " Hz"; })
            .withValueFromStringFunction ([] (const String& s) { return s.getFloatValue(); })));

    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { ParamID::mbSlope, 1 }, "Mono Bass Slope",
        StringArray { "12 dB/oct", "24 dB/oct", "48 dB/oct" }, slope24));

    //--- Width -------------------------------------------------------------------
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { ParamID::width, 1 }, "Side Width", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f,
        AudioParameterFloatAttributes()
            .withLabel ("%")
            .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; })
            .withValueFromStringFunction ([] (const String& s) { return s.getFloatValue(); })));

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamID::collapse, 1 }, "Mono Collapse", false));

    //--- Alignment ---------------------------------------------------------------
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamID::polL, 1 }, "Polarity L", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamID::polR, 1 }, "Polarity R", false));

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { ParamID::align, 1 }, "Align L/R",
        NormalisableRange<float> (-alignMax, alignMax, 0.1f, 0.45f, true), 0.0f,
        AudioParameterFloatAttributes()
            .withLabel ("smp")
            .withStringFromValueFunction ([] (float v, int) { return alignToText (v); })
            .withValueFromStringFunction ([] (const String& s) { return alignFromText (s); })));

    //--- Monitoring --------------------------------------------------------------
    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { ParamID::monitor, 1 }, "Monitor",
        StringArray { "Off", "Solo Mid", "Solo Side", "Solo Side Low" }, monOff));

    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { ParamID::monPoint, 1 }, "Monitor Point",
        StringArray { "Pre (input)", "Post (output)" }, monPre));

    return layout;
}

const std::vector<Preset>& getPresets()
{
    static const std::vector<Preset> presets
    {
        //  name                       mbOn   freq    slope    width  collapse resetAlign
        { "Kick Mono Tight",           true,  150.0f, slope48, 100.0f, false,  false },
        { "Amp Sim Repair",            true,  200.0f, slope24,  70.0f, false,  false },
        { "Subtle Cleanup",            true,   80.0f, slope12, 100.0f, false,  false },
        { "Full Mono Low",             true,  300.0f, slope48, 100.0f, false,  false },
        { "Neutre (tout \xc3\xa0 z\xc3\xa9ro)", false, 120.0f, slope24, 100.0f, false, true },
    };
    return presets;
}
} // namespace monofix
