#pragma once

#include <juce_core/juce_core.h>

namespace monofix
{
/** Result of the low-band cross-correlation search used by the AUTO button. */
struct AlignEstimate
{
    bool   valid = false;
    double alignSamples = 0.0;   // value for the "align" parameter (+ = delay R, - = delay L)
    bool   invert = false;       // one channel needs a polarity flip
    bool   invertLeft = false;   // which one (the quieter one, so the dominant polarity is kept)
    double corrBefore = 0.0;     // low-band correlation of the raw input
    double corrAfter = 0.0;      // low-band correlation after the proposed correction
    juce::String reason;         // why it was rejected (if !valid)
};

/** left/right: band-limited (20-250 Hz) input history. maxLag in samples. */
AlignEstimate estimateAlignment (const float* left, const float* right, int numSamples,
                                 double sampleRate, int maxLag);
} // namespace monofix
