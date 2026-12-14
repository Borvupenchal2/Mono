#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <vector>

namespace monofix
{
//==============================================================================
// Parameter IDs (stable: never rename them, FL Studio stores automation by ID)
namespace ParamID
{
    inline constexpr auto bypass   = "bypass";
    inline constexpr auto mbOn     = "mbOn";
    inline constexpr auto mbFreq   = "mbFreq";
    inline constexpr auto mbSlope  = "mbSlope";
    inline constexpr auto width    = "width";
    inline constexpr auto collapse = "collapse";
    inline constexpr auto polL     = "polL";
    inline constexpr auto polR     = "polR";
    inline constexpr auto align    = "align";
    inline constexpr auto monitor  = "monitor";
    inline constexpr auto monPoint = "monPoint";
}

enum Slope        { slope12 = 0, slope24, slope48 };
enum MonitorMode  { monOff = 0, monMid, monSide, monSideLow };
enum MonitorPoint { monPre = 0, monPost };

inline constexpr float freqMin     = 20.0f;
inline constexpr float freqMax     = 300.0f;
inline constexpr float freqDefault = 120.0f;
inline constexpr float alignMax    = 100.0f;   // samples, both directions

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

/** Text helpers shared by the parameters and the UI. */
juce::String alignToText (float samples);
float        alignFromText (const juce::String& text);

//==============================================================================
struct Preset
{
    const char* name;      // UTF-8
    bool  mbOn;
    float freq;
    int   slope;
    float width;
    bool  collapse;
    bool  resetAlignment;  // only the "Neutre" preset touches polarity / delay
};

const std::vector<Preset>& getPresets();

/** Converts a UTF-8 literal into a juce::String (sources are compiled as UTF-8). */
inline juce::String utf8 (const char* text) { return juce::String::fromUTF8 (text); }
} // namespace monofix
