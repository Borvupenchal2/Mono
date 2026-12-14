/*  MonoFixTests — offline checks of the MonoFix DSP.
    Build with -DMONOFIX_BUILD_TESTS=ON, then run:
        MonoFixTests                      (all DSP tests + CPU bench)
        MonoFixTests --snapshot out.png   (also renders the editor to a PNG)      */

#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <random>
#include <chrono>

using namespace monofix;

static int g_failures = 0, g_checks = 0;

static void check (bool ok, const juce::String& what)
{
    ++g_checks;
    if (! ok) ++g_failures;
    std::printf ("  [%s] %s\n", ok ? " OK " : "FAIL", what.toRawUTF8());
}

static double dB (double x) { return 20.0 * std::log10 (std::max (x, 1e-12)); }

//==============================================================================
struct Harness
{
    std::unique_ptr<MonoFixAudioProcessor> p { std::make_unique<MonoFixAudioProcessor>() };
    double sr;
    int block;

    explicit Harness (double sampleRate = 48000.0, int blockSize = 256) : sr (sampleRate), block (blockSize)
    {
        p->setRateAndBufferSizeDetails (sr, block);
        p->prepareToPlay (sr, block);
    }

    void set (const char* id, float plain)
    {
        auto* prm = p->apvts.getParameter (id);
        prm->setValueNotifyingHost (prm->convertTo0to1 (plain));
    }

    void snap() { p->prepareToPlay (sr, block); }   // jump to targets, no ramps

    void neutral()
    {
        set (ParamID::bypass, 0);   set (ParamID::mbOn, 0);     set (ParamID::mbFreq, 120);
        set (ParamID::mbSlope, 1);  set (ParamID::width, 100);  set (ParamID::collapse, 0);
        set (ParamID::polL, 0);     set (ParamID::polR, 0);     set (ParamID::align, 0);
        set (ParamID::monitor, 0);  set (ParamID::monPoint, 0);
    }

    /** Processes L/R in place with random block sizes (1..block*4) when randomBlocks. */
    void run (std::vector<float>& L, std::vector<float>& R, bool randomBlocks = false, unsigned seed = 1)
    {
        std::mt19937 rng (seed);
        std::uniform_int_distribution<int> dist (1, block * 4);
        juce::MidiBuffer midi;
        size_t pos = 0;
        while (pos < L.size())
        {
            const int n = (int) std::min<size_t> ((size_t) (randomBlocks ? dist (rng) : block), L.size() - pos);
            float* chans[2] = { L.data() + pos, R.data() + pos };
            juce::AudioBuffer<float> buf (chans, 2, n);
            p->processBlock (buf, midi);
            pos += (size_t) n;
        }
    }
};

static std::vector<float> noise (size_t n, unsigned seed, float amp = 0.5f)
{
    std::mt19937 rng (seed);
    std::uniform_real_distribution<float> d (-amp, amp);
    std::vector<float> v (n);
    for (auto& x : v) x = d (rng);
    return v;
}

static double rms (const std::vector<float>& v, size_t from)
{
    double s = 0.0;
    for (size_t i = from; i < v.size(); ++i) s += (double) v[i] * v[i];
    return std::sqrt (s / (double) (v.size() - from));
}

/** Extratone-style kick: pitch sweep 160 -> 50 Hz, re-triggered every `period` s. */
static std::vector<float> kick (size_t n, double sr, double period = 0.06, double delaySamples = 0.0)
{
    std::vector<float> v (n);
    for (size_t i = 0; i < n; ++i)
    {
        const double t  = ((double) i - delaySamples) / sr;
        if (t < 0.0) { v[i] = 0.0f; continue; }
        const double tl = std::fmod (t, period);
        // phase = integral of f(t) = 50 t + 110 * tau * (1 - exp(-t/tau))
        const double tau = 0.012;
        const double ph  = 2.0 * dsp::pi * (50.0 * tl + 110.0 * tau * (1.0 - std::exp (-tl / tau)));
        v[i] = (float) (0.8 * std::tanh (2.5 * std::sin (ph)) * std::exp (-tl / 0.08));
    }
    return v;
}

static double correlation (const std::vector<float>& a, const std::vector<float>& b, size_t from)
{
    double ab = 0, aa = 0, bb = 0;
    for (size_t i = from; i < a.size(); ++i) { ab += (double) a[i] * b[i]; aa += (double) a[i] * a[i]; bb += (double) b[i] * b[i]; }
    return ab / std::sqrt (std::max (1e-30, aa * bb));
}

//==============================================================================
static void testNeutralBitExact()
{
    std::puts ("\n== Neutral settings = bit-exact passthrough");
    for (bool analysis : { false, true })
    {
        Harness h;
        h.neutral(); h.snap();
        h.p->setAnalysisForced (analysis);
        auto L = noise (96000, 1), R = noise (96000, 2);
        const auto L0 = L, R0 = R;
        h.run (L, R, true);
        check (L == L0 && R == R0, juce::String ("neutral, random block sizes, analysis ") + (analysis ? "ON" : "OFF"));
    }
}

static void testBypass()
{
    std::puts ("\n== Bypass");
    Harness h;
    h.set (ParamID::mbOn, 1); h.set (ParamID::mbFreq, 200); h.set (ParamID::width, 30);
    h.set (ParamID::polR, 1); h.set (ParamID::align, 5.5f); h.set (ParamID::monitor, monSideLow);
    h.set (ParamID::bypass, 1);
    h.snap();
    auto L = noise (48000, 3), R = noise (48000, 4);
    const auto L0 = L, R0 = R;
    h.run (L, R, true);
    check (L == L0 && R == R0, "bypassed with aggressive settings: output == input (bit-exact)");

    // bypass engaged while running: after the 10 ms fade the output is the input again
    Harness h2;
    auto A = noise (48000, 5), B = noise (48000, 6);
    h2.run (A, B);                    // settle (default settings active)
    h2.set (ParamID::bypass, 1);
    auto C = noise (48000, 7), D = noise (48000, 8);
    const auto C0 = C, D0 = D;
    h2.run (C, D);
    bool exact = true;
    for (size_t i = 960; i < C.size(); ++i) exact &= (C[i] == C0[i] && D[i] == D0[i]);
    check (exact, "bypass engaged live: bit-exact after the 10 ms crossfade");
}

static void testMidUntouched()
{
    std::puts ("\n== Mid is never touched");
    Harness h;
    h.set (ParamID::mbOn, 1); h.set (ParamID::mbFreq, 250); h.set (ParamID::mbSlope, slope48);
    h.set (ParamID::width, 40); h.snap();
    auto L = noise (96000, 9);
    auto R = L;   // pure mono
    const auto L0 = L;
    h.run (L, R, true);
    check (L == L0 && R == L0, "mono input + Mono Bass 250 Hz/48 dB + width 40 %: output == input (bit-exact)");
}

static void testSideHighPass()
{
    std::puts ("\n== Side high-pass response (fc = 120 Hz), measured vs Butterworth theory");
    const double sr = 48000.0, fc = 120.0;
    const int orders[3] = { 2, 4, 8 };
    const double freqs[] = { 30, 60, 90, 120, 180, 240, 480, 1000 };

    for (int s = 0; s < 3; ++s)
    {
        std::printf ("  slope %d dB/oct:", 6 * orders[s]);
        double worst = 0.0;
        for (double f : freqs)
        {
            Harness h (sr);
            h.set (ParamID::mbOn, 1); h.set (ParamID::mbFreq, (float) fc); h.set (ParamID::mbSlope, (float) s); h.snap();
            const size_t n = 96000;
            std::vector<float> L (n), R (n);
            for (size_t i = 0; i < n; ++i)
            {
                const float v = (float) (0.5 * std::sin (2.0 * dsp::pi * f * (double) i / sr));
                L[i] = v; R[i] = -v;   // pure side
            }
            h.run (L, R);
            std::vector<float> S (n);
            for (size_t i = 0; i < n; ++i) S[i] = 0.5f * (L[i] - R[i]);
            const double measured = dB (rms (S, 48000) / (0.5 / std::sqrt (2.0)));
            const double theory   = dB (1.0 / std::sqrt (1.0 + std::pow (fc / f, 2.0 * orders[s])));
            std::printf ("  %4.0fHz %7.1f", f, measured);
            if (theory > -90.0) worst = std::max (worst, std::abs (measured - theory));
        }
        std::printf ("  dB\n");
        check (worst < 0.2, juce::String ("slope ") + juce::String (6 * orders[s]) + " dB/oct matches Butterworth (max error "
                            + juce::String (worst, 3) + " dB)");
    }
}

static void testAlignment()
{
    std::puts ("\n== L/R alignment");
    {
        Harness h;
        h.neutral(); h.set (ParamID::align, -7.0f); h.snap();
        auto x = noise (48000, 11);
        std::vector<float> L = x, R (x.size(), 0.0f);
        for (size_t i = 7; i < x.size(); ++i) R[i] = x[i - 7];   // R arrives 7 samples late
        h.run (L, R, true);
        bool exact = true;
        for (size_t i = 16; i < L.size(); ++i) exact &= (L[i] == R[i]);
        check (exact, "R late by 7 smp, align = L +7.0: channels identical (bit-exact)");
    }
    {
        Harness h;
        h.neutral(); h.set (ParamID::align, 2.5f); h.snap();
        const double sr = 48000.0;
        std::vector<float> L (48000), R (48000);
        for (size_t i = 0; i < L.size(); ++i)
        {
            auto sig = [&] (double t) { return 0.3 * std::sin (2 * dsp::pi * 55 * t) + 0.2 * std::sin (2 * dsp::pi * 210 * t) + 0.1 * std::sin (2 * dsp::pi * 1500 * t); };
            L[i] = (float) sig (((double) i - 2.5) / sr);   // L late by 2.5 samples
            R[i] = (float) sig ((double) i / sr);
        }
        h.run (L, R);
        double maxErr = 0;
        for (size_t i = 1000; i < L.size(); ++i) maxErr = std::max (maxErr, (double) std::abs (L[i] - R[i]));
        check (maxErr < 2e-3, "fractional 2.5 smp: residual " + juce::String (dB (maxErr), 1) + " dBFS (< -54)");
    }
}

static void testAutoAlign()
{
    std::puts ("\n== AUTO alignment (cross-correlation of the 20-250 Hz band)");
    const double sr = 48000.0;
    const size_t n = 72000;

    auto runCase = [&] (const char* name, std::vector<float> L, std::vector<float> R)
    {
        Harness h (sr);
        h.neutral(); h.snap();
        h.p->setAnalysisForced (true);
        h.run (L, R);
        auto res = h.p->runAutoAlign();
        const float a  = h.p->apvts.getRawParameterValue (ParamID::align)->load();
        const bool pl  = h.p->apvts.getRawParameterValue (ParamID::polL)->load() > 0.5f;
        const bool pr  = h.p->apvts.getRawParameterValue (ParamID::polR)->load() > 0.5f;
        std::printf ("  %-34s -> applied=%d align=%+.1f polL=%d polR=%d\n      \"%s\"\n",
                     name, (int) res.applied, a, (int) pl, (int) pr, res.message.toRawUTF8());
        return std::make_tuple (res.applied, a, pl, pr);
    };

    {
        auto L = kick (n, sr);
        auto R = kick (n, sr, 0.06, 6.0);
        for (auto& v : R) v *= 0.9f;
        auto [ok, a, pl, pr] = runCase ("R late by 6.0 smp", L, R);
        check (ok && std::abs (a + 6.0f) <= 0.3f && ! pl && ! pr, "detects R +6 smp -> align L +6.0");
    }
    {
        auto L = kick (n, sr, 0.06, 3.4);
        auto R = kick (n, sr);
        auto [ok, a, pl, pr] = runCase ("L late by 3.4 smp", L, R);
        check (ok && std::abs (a - 3.4f) <= 0.3f && ! pl && ! pr, "detects L +3.4 smp -> align R +3.4");
    }
    {
        auto L = kick (n, sr);
        auto R = kick (n, sr, 0.06, 3.0);
        for (auto& v : R) v *= -0.8f;   // inverted + quieter
        auto [ok, a, pl, pr] = runCase ("R inverted and late by 3 smp", L, R);
        check (ok && std::abs (a + 3.0f) <= 0.3f && pr && ! pl, "detects polarity on R + 3 smp");
    }
    {
        // decorrelated low end (real stereo, not a delay): must refuse
        auto L = noise (n, 21), R = noise (n, 22);
        auto [ok, a, pl, pr] = runCase ("independent L/R noise", L, R);
        check (! ok && a == 0.0f, "refuses to 'align' decorrelated material");
    }
    {
        std::vector<float> L (n, 0.0f), R (n, 0.0f);
        auto [ok, a, pl, pr] = runCase ("silence", L, R);
        check (! ok, "refuses on silence");
    }
}

static void testMonitoring()
{
    std::puts ("\n== Monitoring");
    const double sr = 48000.0;
    const size_t n = 96000;
    std::vector<float> L0 (n), R0 (n);
    for (size_t i = 0; i < n; ++i)
    {
        const double t = (double) i / sr;
        const double side = 0.25 * std::sin (2 * dsp::pi * 50 * t) + 0.25 * std::sin (2 * dsp::pi * 2000 * t);
        const double mid  = 0.3 * std::sin (2 * dsp::pi * 70 * t);
        L0[i] = (float) (mid + side);
        R0[i] = (float) (mid - side);
    }

    auto tone = [&] (const std::vector<float>& x, double f)   // amplitude of one sine component
    {
        double re = 0, im = 0;
        for (size_t i = 48000; i < x.size(); ++i)
        {
            const double ph = 2 * dsp::pi * f * (double) i / sr;
            re += x[i] * std::cos (ph); im += x[i] * std::sin (ph);
        }
        return 2.0 * std::sqrt (re * re + im * im) / (double) (x.size() - 48000);
    };

    {
        Harness h; h.set (ParamID::mbFreq, 120); h.set (ParamID::mbSlope, slope48);
        h.set (ParamID::monitor, monSideLow); h.set (ParamID::monPoint, monPre); h.snap();
        auto L = L0, R = R0; h.run (L, R);
        const double a50 = tone (L, 50), a2k = tone (L, 2000), a70 = tone (L, 70);
        std::printf ("  SIDE LOW / AVANT : 50 Hz side %.3f (expect 0.25), 2 kHz side %.1f dB, 70 Hz mid %.1f dB, L==R %d\n",
                     a50, dB (a2k / 0.25), dB (a70 / 0.3), (int) (L == R));
        check (std::abs (a50 - 0.25) < 0.01 && dB (a2k / 0.25) < -80 && dB (a70 / 0.3) < -80 && L == R,
               "SIDE LOW (pre) plays only the side below the cutoff, in mono");
    }
    {
        Harness h; h.set (ParamID::mbFreq, 120); h.set (ParamID::mbSlope, slope48);
        h.set (ParamID::monitor, monSideLow); h.set (ParamID::monPoint, monPost); h.snap();
        auto L = L0, R = R0; h.run (L, R);
        const double a50 = tone (L, 50);
        std::printf ("  SIDE LOW / APRES : 50 Hz side residual %.1f dB\n", dB (a50 / 0.25));
        check (dB (a50 / 0.25) < -50, "SIDE LOW (post) is silent once the Mono Bass works");
    }
    {
        Harness h; h.neutral(); h.set (ParamID::monitor, monMid); h.snap();
        auto L = L0, R = R0; h.run (L, R);
        check (std::abs (tone (L, 70) - 0.3) < 0.005 && dB (tone (L, 50)) < -100, "MID solo = (L+R)/2");
    }
}

static void testStateRoundTrip()
{
    std::puts ("\n== Project save / reload");
    Harness a;
    a.p->applyPreset (1);   // Amp Sim Repair
    a.set (ParamID::align, -4.2f); a.set (ParamID::polR, 1); a.set (ParamID::monitor, monSideLow);
    juce::MemoryBlock mb;
    a.p->getStateInformation (mb);

    Harness b;
    b.p->setStateInformation (mb.getData(), (int) mb.getSize());
    bool same = true;
    for (auto* prm : a.p->getParameters())
        if (auto* ra = dynamic_cast<juce::RangedAudioParameter*> (prm))
            same &= std::abs (ra->getValue() - b.p->apvts.getParameter (ra->getParameterID())->getValue()) < 1e-6f;
    check (same && b.p->getPresetName() == "Amp Sim Repair", "all parameters + preset name restored");
}

static void testStress()
{
    std::puts ("\n== Stress: random automation of every parameter, every block");
    Harness h (44100.0, 64);
    h.p->setAnalysisForced (true);
    std::mt19937 rng (77);
    std::uniform_real_distribution<float> u (0.0f, 1.0f);
    const char* ids[] = { ParamID::bypass, ParamID::mbOn, ParamID::mbFreq, ParamID::mbSlope, ParamID::width,
                          ParamID::collapse, ParamID::polL, ParamID::polR, ParamID::align, ParamID::monitor, ParamID::monPoint };
    bool finite = true; float peak = 0;
    for (int blk = 0; blk < 6000; ++blk)
    {
        auto* prm = h.p->apvts.getParameter (ids[blk % 11]);
        prm->setValueNotifyingHost (u (rng));
        auto L = noise (64, (unsigned) blk), R = noise (64, (unsigned) blk + 99999);
        h.run (L, R);
        for (size_t i = 0; i < 64; ++i)
        {
            finite &= std::isfinite (L[i]) && std::isfinite (R[i]);
            peak = std::max ({ peak, std::abs (L[i]), std::abs (R[i]) });
        }
        if (blk % 500 == 0) { monofix::AnalysisFrame f[64]; while (h.p->pullAnalysisFrames (f, 64) > 0) {} }
    }
    check (finite && peak < 3.0f, "no NaN/Inf, bounded output (peak " + juce::String (peak, 2) + ")");
}

static void testCpu()
{
    std::puts ("\n== CPU (48 kHz, 256-sample blocks, 60 s of stereo audio, one core)");
    auto bench = [] (const char* name, std::function<void (Harness&)> setup, bool analysis)
    {
        Harness h (48000.0, 256);
        setup (h); h.snap();
        h.p->setAnalysisForced (analysis);
        auto L = noise (48000 * 60, 1), R = noise (48000 * 60, 2);
        const auto t0 = std::chrono::high_resolution_clock::now();
        h.run (L, R);
        const double secs = std::chrono::duration<double> (std::chrono::high_resolution_clock::now() - t0).count();
        std::printf ("  %-48s %6.3f s  -> %5.2f %% of a core\n", name, secs, 100.0 * secs / 60.0);
    };

    bench ("neutral (true bypass internal)", [] (Harness& h) { h.neutral(); }, false);
    bench ("Mono Bass on (default), window closed", [] (Harness&) {}, false);
    bench ("everything active, window closed", [] (Harness& h) {
        h.set (ParamID::width, 70); h.set (ParamID::align, -3.3f); h.set (ParamID::polR, 1); h.set (ParamID::monitor, monSideLow); }, false);
    bench ("everything active, window OPEN (analysis)", [] (Harness& h) {
        h.set (ParamID::width, 70); h.set (ParamID::align, -3.3f); h.set (ParamID::polR, 1); h.set (ParamID::monitor, monSideLow); }, true);
}

//==============================================================================
static void snapshot (const juce::File& file)
{
    std::puts ("\n== Editor snapshot");
    juce::ScopedJuceInitialiser_GUI gui;

    const double sr = 48000.0;
    Harness h (sr, 256);
    h.set (ParamID::mbFreq, 120); h.set (ParamID::mbSlope, slope24); h.set (ParamID::width, 85);
    h.snap();

   #if JUCE_MAJOR_VERSION >= 8
    std::unique_ptr<juce::AudioProcessorEditor> ed (h.p->createEditorAndMakeActive());
   #else
    std::unique_ptr<juce::AudioProcessorEditor> ed (h.p->createEditorIfNeeded());
   #endif
    auto* editor = dynamic_cast<MonoFixAudioProcessorEditor*> (ed.get());

    // "amp-sim gone wrong": kick + anti-phase 50 Hz + low side bleed + decorrelated hats
    const size_t n = (size_t) (sr * 1.5);
    auto k = kick (n, sr);
    auto bleed = noise (n, 31, 0.35f), hatL = noise (n, 32, 0.05f), hatR = noise (n, 33, 0.05f);
    double lp = 0, lp2 = 0;
    std::vector<float> L (n), R (n);
    for (size_t i = 0; i < n; ++i)
    {
        lp  += 0.01 * (bleed[i] - lp);   lp2 += 0.01 * (lp - lp2);    // ~75 Hz low-passed bleed
        const double t = (double) i / sr;
        const double anti = 0.45 * std::sin (2 * dsp::pi * 52 * t);                   // anti-phase sub
        const double amp  = 0.10 * std::sin (2 * dsp::pi * 200 * t + 1.6 * std::sin (2 * dsp::pi * 0.7 * t));
        L[i] = (float) (0.6 * k[i] + lp2 * 2.2 + anti + amp + hatL[i] + 0.6 * hatR[i]);
        R[i] = (float) (0.6 * k[i] - lp2 * 2.2 - anti - 0.3 * amp + hatR[i] + 0.6 * hatL[i]);
    }

    for (size_t pos = 0; pos < n; pos += 1600)
    {
        std::vector<float> a (L.begin() + (long) pos, L.begin() + (long) std::min (n, pos + 1600));
        std::vector<float> b (R.begin() + (long) pos, R.begin() + (long) std::min (n, pos + 1600));
        h.run (a, b);
        editor->refreshDisplays();
    }

    for (float scale : { 1.0f, 1.3f })
    {
        editor->setSize (juce::roundToInt (980 * scale), juce::roundToInt (620 * scale));
        editor->refreshDisplays();
        auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        auto out = scale == 1.0f ? file : file.getSiblingFile (file.getFileNameWithoutExtension() + "_130.png");
        out.deleteFile();
        juce::FileOutputStream os (out);
        juce::PNGImageFormat png;
        check (os.openedOk() && png.writeImageToStream (img, os), "wrote " + out.getFullPathName());
    }
    editor->setSize (980, 620);
    ed.reset();
}

//==============================================================================
int main (int argc, char* argv[])
{
    std::puts ("MonoFix DSP tests");
    juce::ScopedJuceInitialiser_GUI init;   // message manager (parameters, value trees)

    testNeutralBitExact();
    testBypass();
    testMidUntouched();
    testSideHighPass();
    testAlignment();
    testAutoAlign();
    testMonitoring();
    testStateRoundTrip();
    testStress();

    bool skipBench = false;
    juce::File snap;
    for (int i = 1; i < argc; ++i)
    {
        if (juce::String (argv[i]) == "--snapshot" && i + 1 < argc) snap = juce::File::getCurrentWorkingDirectory().getChildFile (argv[++i]);
        if (juce::String (argv[i]) == "--no-bench") skipBench = true;
    }

    if (! skipBench) testCpu();
    if (snap != juce::File()) snapshot (snap);

    std::printf ("\n%d checks, %d failure(s)\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
