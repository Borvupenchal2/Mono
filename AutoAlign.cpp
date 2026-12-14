#include "AutoAlign.h"
#include "Params.h"
#include <cmath>
#include <vector>

namespace monofix
{
AlignEstimate estimateAlignment (const float* l, const float* r, int n, double sampleRate, int maxLag)
{
    AlignEstimate res;

    if (n < (int) (sampleRate * 0.25) || n <= 4 * maxLag)
    {
        res.reason = utf8 ("Pas assez d'historique : laisse jouer le son ~1 s puis reclique AUTO.");
        return res;
    }

    // Analysis window: [K, n-K) so every lag in [-K, K] stays inside the buffer.
    const int K = maxLag;
    const int begin = K, end = n - K;

    double el = 0.0;
    for (int i = begin; i < end; ++i)
        el += (double) l[i] * l[i];

    // prefix sums of r^2 -> energy of the shifted right window for each lag
    std::vector<double> pr ((size_t) n + 1, 0.0);
    for (int i = 0; i < n; ++i)
        pr[(size_t) i + 1] = pr[(size_t) i] + (double) r[i] * r[i];

    const double meanSqL = el / (double) (end - begin);
    const double meanSqR = (pr[(size_t) end] - pr[(size_t) begin]) / (double) (end - begin);
    const double floorMs = std::pow (10.0, -70.0 / 10.0);   // -70 dBFS

    if (meanSqL < floorMs || meanSqR < floorMs)
    {
        res.reason = utf8 ("Signal trop faible dans les basses : lance la lecture puis clique AUTO.");
        return res;
    }

    // normalised cross-correlation rho(k) = sum l[i] r[i+k] / sqrt(El * Er(k))
    std::vector<double> rho ((size_t) (2 * K + 1));
    for (int k = -K; k <= K; ++k)
    {
        double c = 0.0;
        const float* rs = r + k;
        for (int i = begin; i < end; ++i)
            c += (double) l[i] * rs[i];

        const double er = pr[(size_t) (end + k)] - pr[(size_t) (begin + k)];
        rho[(size_t) (k + K)] = c / std::sqrt (std::max (1e-30, el * er));
    }

    int kPos = 0, kNeg = 0;
    for (int i = 0; i <= 2 * K; ++i)
    {
        if (rho[(size_t) i] > rho[(size_t) kPos]) kPos = i;
        if (rho[(size_t) i] < rho[(size_t) kNeg]) kNeg = i;
    }

    // prefer "no polarity flip" unless the inverted match is clearly better
    const bool invert = (-rho[(size_t) kNeg]) > rho[(size_t) kPos] + 0.05;
    const int  best   = invert ? kNeg : kPos;
    const double sign = invert ? -1.0 : 1.0;
    const double peak = sign * rho[(size_t) best];

    res.corrBefore = rho[(size_t) K];

    if (best == 0 || best == 2 * K)
    {
        res.reason = utf8 ("Décalage hors plage (> ") + juce::String (K) + utf8 (" smp) : ce n'est pas un simple défaut d'alignement.");
        return res;
    }

    if (peak < 0.5)
    {
        res.reason = utf8 ("Basses trop décorrélées (max ") + juce::String (peak, 2)
                   + utf8 (") : ce n'est pas un décalage, c'est de la vraie stéréo. Laisse le Mono Bass faire le travail.");
        return res;
    }

    // sub-sample refinement (parabolic interpolation around the peak)
    const double ym = sign * rho[(size_t) best - 1];
    const double y0 = peak;
    const double yp = sign * rho[(size_t) best + 1];
    const double den = ym - 2.0 * y0 + yp;
    const double delta = std::abs (den) > 1e-12 ? juce::jlimit (-0.5, 0.5, 0.5 * (ym - yp) / den) : 0.0;

    const double lag = (double) (best - K) + delta;   // > 0 : R arrives late

    // R late by d -> delay L by d -> negative align value (and vice versa)
    double align = -lag;
    align = std::round (align * 10.0) / 10.0;
    if (std::abs (align) < 0.1)
        align = 0.0;

    res.valid        = true;
    res.alignSamples = juce::jlimit (-(double) alignMax, (double) alignMax, align);
    res.invert       = invert;
    res.invertLeft   = invert && (meanSqL < meanSqR);
    res.corrAfter    = peak;
    return res;
}
} // namespace monofix
