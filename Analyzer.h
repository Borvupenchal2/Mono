#pragma once

#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include <memory>
#include <vector>

namespace monofix
{
inline constexpr int kNumBands = 8;
inline constexpr int kNumCorr  = kNumBands + 1;   // + full-band ("GLOBAL")
inline constexpr int kNumLowBandsForAlign = 5;    // bands 0..4 = 20..250 Hz

/** Band edges in Hz. Five of the eight bands sit below 250 Hz: that is the zone
    where a kick split / amp sim usually breaks the phase.                      */
inline constexpr float kBandEdges[kNumBands + 1] = { 20.0f, 40.0f, 63.0f, 100.0f, 160.0f,
                                                     250.0f, 630.0f, 2500.0f, 20000.0f };

/** One analysis frame (~10 ms of audio) sent from the audio thread to the UI. */
struct AnalysisFrame
{
    int   numSamples = 0;
    float inPeak[2]  {}, inSumSq[2]  {};
    float outPeak[2] {}, outSumSq[2] {};
    float sideSumSq = 0.0f;      // side after alignment, before Mono Bass
    float sideMbSumSq = 0.0f;    // side after Mono Bass (before width)
    float removedSumSq = 0.0f;   // what the Mono Bass took out of the side
    float removedPeak = 0.0f;
    float corrIn [kNumCorr][3] {};   // sum L*L, R*R, L*R  (input)
    float corrOut[kNumCorr][3] {};   // same for the corrected output
};

//==============================================================================
/** Meters + multiband correlation + low-band history for AUTO alignment.
    Runs on the audio thread only while the editor is open.                     */
class Analyzer
{
public:
    Analyzer();

    void prepare (double sampleRate);   // not realtime-safe (may allocate)
    void reset() noexcept;              // realtime-safe

    /** inL/inR: plugin input. corrL/corrR: corrected stereo signal (pre-monitor).
        outL/outR: what actually leaves the plugin. side/sideMb: side channel
        before/after the Mono Bass.                                              */
    inline void push (float inL, float inR, float corrL, float corrR,
                      float outL, float outR, float side, float sideMb) noexcept;

    /** Call once at the end of every processBlock. */
    void endBlock() noexcept;

    // UI thread ---------------------------------------------------------------
    int pullFrames (AnalysisFrame* dest, int maxFrames) noexcept;

    /** Copies the most recent low-band (20-250 Hz) input history. */
    bool copyLowBandHistory (std::vector<float>& left, std::vector<float>& right,
                             int maxSamples, double& sampleRateOut) const;

private:
    using Vec = juce::dsp::SIMDRegister<float>;
    static_assert (Vec::SIMDNumElements == 4, "Analyzer expects 4-lane float SIMD (SSE / NEON)");

    struct VCoeffs { Vec a1, a2, a3, k; };
    struct VState  { Vec ic1, ic2; };

    static inline Vec svfHP (VState& s, const VCoeffs& c, const Vec& v0) noexcept
    {
        const Vec v3 = v0 - s.ic2;
        const Vec v1 = c.a1 * s.ic1 + c.a2 * v3;
        const Vec v2 = s.ic2 + c.a2 * s.ic1 + c.a3 * v3;
        s.ic1 = v1 + v1 - s.ic1;
        s.ic2 = v2 + v2 - s.ic2;
        return v0 - c.k * v1 - v2;
    }

    static inline Vec svfLP (VState& s, const VCoeffs& c, const Vec& v0) noexcept
    {
        const Vec v3 = v0 - s.ic2;
        const Vec v1 = c.a1 * s.ic1 + c.a2 * v3;
        const Vec v2 = s.ic2 + c.a2 * s.ic1 + c.a3 * v3;
        s.ic1 = v1 + v1 - s.ic1;
        s.ic2 = v2 + v2 - s.ic2;
        return v2;
    }

    void flushFrame() noexcept;
    void clearAccumulators() noexcept;

    double sampleRate = 44100.0;
    int frameLength = 441;

    // band filters: LR4 high-pass at the lower edge + LR4 low-pass at the upper edge
    VCoeffs hpC[kNumBands], lpC[kNumBands];
    VState  st[kNumBands][4];

    // accumulators for the current frame
    Vec   accSq[kNumCorr];
    float accLRin[kNumCorr] {}, accLRout[kNumCorr] {};
    AnalysisFrame cur;
    int count = 0;

    // lock-free single-producer / single-consumer frame queue
    static constexpr int fifoSize = 256;
    juce::AbstractFifo fifo { fifoSize };
    std::vector<AnalysisFrame> frames;

    // low-band history ring (for AUTO alignment)
    std::unique_ptr<std::atomic<float>[]> ringL, ringR;
    int ringSize = 0, ringMask = 0;
    int64_t written = 0;
    std::atomic<int64_t> publishedWritten { 0 };
    std::atomic<double>  publishedRate { 44100.0 };
    mutable juce::SpinLock ringLock;   // only guards (re)allocation vs. UI copies
};

//==============================================================================
inline void Analyzer::push (float inL, float inR, float corrL, float corrR,
                            float outL, float outR, float side, float sideMb) noexcept
{
    // --- meters -------------------------------------------------------------
    cur.inPeak[0]  = std::max (cur.inPeak[0],  std::abs (inL));
    cur.inPeak[1]  = std::max (cur.inPeak[1],  std::abs (inR));
    cur.outPeak[0] = std::max (cur.outPeak[0], std::abs (outL));
    cur.outPeak[1] = std::max (cur.outPeak[1], std::abs (outR));
    cur.inSumSq[0]  += inL * inL;
    cur.inSumSq[1]  += inR * inR;
    cur.outSumSq[0] += outL * outL;
    cur.outSumSq[1] += outR * outR;

    const float removed = side - sideMb;
    cur.sideSumSq    += side * side;
    cur.sideMbSumSq  += sideMb * sideMb;
    cur.removedSumSq += removed * removed;
    cur.removedPeak   = std::max (cur.removedPeak, std::abs (removed));

    // --- multiband correlation: lanes = { inL, inR, corrL, corrR } -----------
    alignas (16) float lanes[4] = { inL, inR, corrL, corrR };
    const Vec x = Vec::fromRawArray (lanes);

    accSq[kNumBands] += x * x;
    accLRin [kNumBands] += inL * inR;
    accLRout[kNumBands] += corrL * corrR;

    float lowL = 0.0f, lowR = 0.0f;

    for (int b = 0; b < kNumBands; ++b)
    {
        Vec y = svfHP (st[b][0], hpC[b], x);
        y     = svfHP (st[b][1], hpC[b], y);

        if (b < kNumBands - 1)
        {
            y = svfLP (st[b][2], lpC[b], y);
            y = svfLP (st[b][3], lpC[b], y);
        }

        accSq[b] += y * y;
        y.copyToRawArray (lanes);
        accLRin [b] += lanes[0] * lanes[1];
        accLRout[b] += lanes[2] * lanes[3];

        if (b < kNumLowBandsForAlign)
        {
            lowL += lanes[0];
            lowR += lanes[1];
        }
    }

    // --- low-band history for AUTO ----------------------------------------------
    if (ringSize > 0)
    {
        const int idx = (int) (written & ringMask);
        ringL[(size_t) idx].store (lowL, std::memory_order_relaxed);
        ringR[(size_t) idx].store (lowR, std::memory_order_relaxed);
        ++written;
    }

    if (++count >= frameLength)
        flushFrame();
}
} // namespace monofix
