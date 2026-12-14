#pragma once

#include <algorithm>
#include <array>
#include <cmath>

/*  Small, allocation-free DSP building blocks.
    Everything in the audio path runs in double precision: an M/S encode/decode
    round trip is then bit-exact for float input, so neutral settings do not
    colour the signal at all.                                                    */

namespace monofix::dsp
{
inline constexpr double pi = 3.14159265358979323846;

// Butterworth section Q values (cascades of 2nd-order sections)
inline constexpr double bwQ2[1] = { 0.70710678118654752 };
inline constexpr double bwQ4[2] = { 0.54119610014619698, 1.30656296487637652 };
inline constexpr double bwQ8[4] = { 0.50979557910415917, 0.60134488693504528,
                                    0.89997622313641570, 2.56291544774150617 };

inline double prewarp (double freq, double sampleRate) noexcept
{
    const double f = std::min (freq, sampleRate * 0.49);
    return std::tan (pi * f / sampleRate);
}

//==============================================================================
/** TPT / "Cytomic" state-variable filter: zero-delay feedback, stable under fast
    cutoff modulation, well behaved at very low cutoff/sample-rate ratios.      */
struct SVFCoeffs
{
    double a1 = 1.0, a2 = 0.0, a3 = 0.0, k = 1.41421356;

    void set (double g, double q) noexcept
    {
        k  = 1.0 / q;
        a1 = 1.0 / (1.0 + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
};

struct SVF
{
    double ic1 = 0.0, ic2 = 0.0;

    void reset() noexcept { ic1 = ic2 = 0.0; }

    inline double highpass (const SVFCoeffs& c, double v0) noexcept
    {
        const double v3 = v0 - ic2;
        const double v1 = c.a1 * ic1 + c.a2 * v3;
        const double v2 = ic2 + c.a2 * ic1 + c.a3 * v3;
        ic1 = 2.0 * v1 - ic1;
        ic2 = 2.0 * v2 - ic2;
        return v0 - c.k * v1 - v2;
    }

    inline double lowpass (const SVFCoeffs& c, double v0) noexcept
    {
        const double v3 = v0 - ic2;
        const double v1 = c.a1 * ic1 + c.a2 * v3;
        const double v2 = ic2 + c.a2 * ic1 + c.a3 * v3;
        ic1 = 2.0 * v1 - ic1;
        ic2 = 2.0 * v2 - ic2;
        return v2;
    }
};

/** Fixed-order Butterworth high-pass (NumStages x 2nd order). */
template <size_t NumStages>
struct ButterworthHP
{
    std::array<SVFCoeffs, NumStages> c;
    std::array<SVF, NumStages> s;

    void setCutoff (double g, const double* qs) noexcept
    {
        for (size_t i = 0; i < NumStages; ++i)
            c[i].set (g, qs[i]);
    }

    void reset() noexcept { for (auto& f : s) f.reset(); }

    inline double process (double x) noexcept
    {
        for (size_t i = 0; i < NumStages; ++i)
            x = s[i].highpass (c[i], x);
        return x;
    }
};

/** Butterworth low-pass whose order follows the slope selector (2, 4 or 8). */
struct VariableButterworthLP
{
    int numStages = 2;
    std::array<SVFCoeffs, 4> c;
    std::array<SVF, 4> s;

    void configure (int slopeIndex, double g) noexcept
    {
        const double* qs = slopeIndex == 0 ? bwQ2 : (slopeIndex == 1 ? bwQ4 : bwQ8);
        numStages = slopeIndex == 0 ? 1 : (slopeIndex == 1 ? 2 : 4);

        for (int i = 0; i < numStages; ++i)
            c[(size_t) i].set (g, qs[i]);
    }

    void reset() noexcept { for (auto& f : s) f.reset(); }

    inline double process (double x) noexcept
    {
        for (int i = 0; i < numStages; ++i)
            x = s[(size_t) i].lowpass (c[(size_t) i], x);
        return x;
    }
};

//==============================================================================
/** Linear ramp used for every click-free parameter change. */
struct Ramp
{
    double current = 0.0, target = 0.0, step = 0.0;
    int remaining = 0, length = 1;

    void setLength (int numSamples) noexcept { length = std::max (1, numSamples); }

    void reset (double v) noexcept
    {
        current = target = v;
        step = 0.0;
        remaining = 0;
    }

    void setTarget (double t) noexcept
    {
        if (t == target)
            return;

        target = t;
        remaining = length;
        step = (target - current) / (double) remaining;
    }

    inline double next() noexcept
    {
        if (remaining > 0)
        {
            --remaining;
            current = (remaining == 0) ? target : current + step;
        }
        return current;
    }

    bool isActive() const noexcept       { return remaining > 0; }
    bool isAt (double v) const noexcept  { return remaining == 0 && current == v; }
};

//==============================================================================
/** Short fractional delay line (3rd-order Lagrange). Exact at integer delays,
    and a delay of 0 returns the current input sample untouched.               */
struct FracDelay
{
    static constexpr int size = 256, mask = size - 1;   // > alignMax + 4
    std::array<double, size> buf {};
    int w = 0;

    void reset() noexcept { buf.fill (0.0); w = 0; }

    inline void push (double x) noexcept
    {
        w = (w + 1) & mask;
        buf[(size_t) w] = x;
    }

    inline double tap (int delay) const noexcept { return buf[(size_t) ((w - delay) & mask)]; }

    inline double read (double d) const noexcept
    {
        if (d <= 0.0)
            return buf[(size_t) w];

        const int    D = (int) d;
        const double f = d - (double) D;

        if (f == 0.0)
            return tap (D);

        // 4 taps around the read position, nodes at 0..3, position x
        const int    base = D >= 1 ? D - 1 : 0;
        const double x    = D >= 1 ? 1.0 + f : f;

        const double y0 = tap (base), y1 = tap (base + 1), y2 = tap (base + 2), y3 = tap (base + 3);
        const double xm1 = x - 1.0, xm2 = x - 2.0, xm3 = x - 3.0;

        return y0 * (-xm1 * xm2 * xm3 / 6.0)
             + y1 * ( x   * xm2 * xm3 / 2.0)
             + y2 * (-x   * xm1 * xm3 / 2.0)
             + y3 * ( x   * xm1 * xm2 / 6.0);
    }
};
} // namespace monofix::dsp
