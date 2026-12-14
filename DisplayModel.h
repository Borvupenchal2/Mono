#pragma once

#include "Analyzer.h"
#include <cmath>

namespace monofix
{
/** UI-side ballistics: turns raw analysis frames into display values. */
struct DisplayModel
{
    static constexpr double corrTau  = 0.25;   // s, correlation integration
    static constexpr double rmsTau   = 0.30;   // s, RMS window
    static constexpr double peakFall = 24.0;   // dB / s
    static constexpr double holdTime = 1.5;    // s
    static constexpr double activeFloorMs = 3.16e-7;   // -65 dBFS mean square

    // ---- outputs -------------------------------------------------------------
    float corrIn[kNumCorr] {}, corrOut[kNumCorr] {};
    bool  activeIn[kNumCorr] {}, activeOut[kNumCorr] {};

    float inPeakDb[2]  { -100.0f, -100.0f }, inRmsDb[2]  { -100.0f, -100.0f }, inHoldDb[2]  { -100.0f, -100.0f };
    float outPeakDb[2] { -100.0f, -100.0f }, outRmsDb[2] { -100.0f, -100.0f }, outHoldDb[2] { -100.0f, -100.0f };
    float removedRmsDb = -100.0f, removedPeakDb = -100.0f;
    float sideReductionDb = 0.0f;
    bool  sideValid = false;

    void reset() { *this = DisplayModel(); }

    void ingest (const AnalysisFrame& f, double sampleRate)
    {
        if (f.numSamples <= 0 || sampleRate <= 0.0)
            return;

        const double n  = (double) f.numSamples;
        const double dt = n / sampleRate;
        const double aC = std::exp (-dt / corrTau);
        const double aR = std::exp (-dt / rmsTau);

        // correlation: leaky sums -> energy-weighted correlation per band
        nC = nC * aC + n;
        for (int b = 0; b < kNumCorr; ++b)
            for (int k = 0; k < 3; ++k)
            {
                cIn [b][k] = cIn [b][k] * aC + f.corrIn [b][k];
                cOut[b][k] = cOut[b][k] * aC + f.corrOut[b][k];
            }

        for (int b = 0; b < kNumCorr; ++b)
        {
            corrIn[b]  = corr (cIn[b],  activeIn[b]);
            corrOut[b] = corr (cOut[b], activeOut[b]);
        }

        // RMS
        nR = nR * aR + n;
        for (int ch = 0; ch < 2; ++ch)
        {
            msIn[ch]  = msIn[ch]  * aR + f.inSumSq[ch];
            msOut[ch] = msOut[ch] * aR + f.outSumSq[ch];
            inRmsDb[ch]  = toDb (std::sqrt (msIn[ch]  / nR));
            outRmsDb[ch] = toDb (std::sqrt (msOut[ch] / nR));

            bumpPeak (inPeakDb[ch],  inHoldDb[ch],  inHoldAge[ch],  toDb (f.inPeak[ch]));
            bumpPeak (outPeakDb[ch], outHoldDb[ch], outHoldAge[ch], toDb (f.outPeak[ch]));
        }

        side    = side    * aR + f.sideSumSq;
        sideMb  = sideMb  * aR + f.sideMbSumSq;
        removed = removed * aR + f.removedSumSq;
        removedRmsDb  = toDb (std::sqrt (removed / nR));
        removedPeakDb = std::max (toDb (f.removedPeak), removedPeakDb);

        sideValid = side / nR > activeFloorMs;
        sideReductionDb = sideValid ? (float) (10.0 * std::log10 (std::max (sideMb, 1e-20) / side)) : 0.0f;
    }

    /** Peak fall-off, called once per UI tick. */
    void tick (double dt)
    {
        const float fall = (float) (peakFall * dt);
        for (int ch = 0; ch < 2; ++ch)
        {
            inPeakDb[ch]  = std::max (-100.0f, inPeakDb[ch]  - fall);
            outPeakDb[ch] = std::max (-100.0f, outPeakDb[ch] - fall);
            decayHold (inHoldDb[ch],  inHoldAge[ch],  dt);
            decayHold (outHoldDb[ch], outHoldAge[ch], dt);
        }
        removedPeakDb = std::max (-100.0f, removedPeakDb - fall);
    }

    static float toDb (double linear) { return linear > 1e-5 ? (float) (20.0 * std::log10 (linear)) : -100.0f; }

private:
    float corr (const double (&c)[3], bool& active) const
    {
        const double ms = (c[0] + c[1]) * 0.5 / std::max (1.0, nC);
        active = ms > activeFloorMs;
        if (! active)
            return 0.0f;

        const double den = std::sqrt (c[0] * c[1]);
        if (den <= 1e-30)
            return 0.0f;   // one side silent: fully uncorrelated

        return (float) std::max (-1.0, std::min (1.0, c[2] / den));
    }

    static void bumpPeak (float& peak, float& hold, double& age, float v)
    {
        peak = std::max (peak, v);
        if (v >= hold) { hold = v; age = 0.0; }
    }

    static void decayHold (float& hold, double& age, double dt)
    {
        age += dt;
        if (age > holdTime)
            hold = std::max (-100.0f, hold - (float) (peakFall * 2.0 * dt));
    }

    double cIn[kNumCorr][3] {}, cOut[kNumCorr][3] {};
    double nC = 0.0, nR = 0.0;
    double msIn[2] {}, msOut[2] {};
    double side = 0.0, sideMb = 0.0, removed = 0.0;
    double inHoldAge[2] {}, outHoldAge[2] {};
};
} // namespace monofix
