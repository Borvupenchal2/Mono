#include "Analyzer.h"
#include "DSP.h"

namespace monofix
{
Analyzer::Analyzer()
{
    frames.resize ((size_t) fifoSize);
    prepare (44100.0);
}

void Analyzer::prepare (double newSampleRate)
{
    sampleRate  = newSampleRate > 0.0 ? newSampleRate : 44100.0;
    frameLength = std::max (32, (int) std::lround (sampleRate * 0.010));   // 10 ms frames

    auto makeCoeffs = [this] (double freq)
    {
        dsp::SVFCoeffs c;
        c.set (dsp::prewarp (freq, sampleRate), dsp::bwQ2[0]);   // LR4 = 2 x Butterworth 2nd order
        return VCoeffs { Vec::expand ((float) c.a1), Vec::expand ((float) c.a2),
                         Vec::expand ((float) c.a3), Vec::expand ((float) c.k) };
    };

    for (int b = 0; b < kNumBands; ++b)
    {
        hpC[b] = makeCoeffs (kBandEdges[b]);
        lpC[b] = makeCoeffs (kBandEdges[b + 1]);
    }

    // ~1.5 s of low-band history, power of two
    const int wanted = juce::nextPowerOfTwo ((int) (sampleRate * 1.5));

    if (wanted != ringSize)
    {
        const juce::SpinLock::ScopedLockType sl (ringLock);
        ringL.reset (new std::atomic<float>[(size_t) wanted]);
        ringR.reset (new std::atomic<float>[(size_t) wanted]);
        ringSize = wanted;
        ringMask = wanted - 1;
    }

    publishedRate.store (sampleRate);
    reset();
}

void Analyzer::reset() noexcept
{
    for (auto& band : st)
        for (auto& s : band)
            s = { Vec::expand (0.0f), Vec::expand (0.0f) };

    clearAccumulators();
    written = 0;
    publishedWritten.store (0, std::memory_order_release);
}

void Analyzer::clearAccumulators() noexcept
{
    for (auto& a : accSq) a = Vec::expand (0.0f);
    std::fill (std::begin (accLRin),  std::end (accLRin),  0.0f);
    std::fill (std::begin (accLRout), std::end (accLRout), 0.0f);
    cur = {};
    count = 0;
}

void Analyzer::flushFrame() noexcept
{
    cur.numSamples = count;

    for (int b = 0; b < kNumCorr; ++b)
    {
        alignas (16) float sq[4];
        accSq[b].copyToRawArray (sq);
        cur.corrIn [b][0] = sq[0];  cur.corrIn [b][1] = sq[1];  cur.corrIn [b][2] = accLRin[b];
        cur.corrOut[b][0] = sq[2];  cur.corrOut[b][1] = sq[3];  cur.corrOut[b][2] = accLRout[b];
    }

    if (fifo.getFreeSpace() > 0)
    {
        const auto scope = fifo.write (1);
        if (scope.blockSize1 > 0)       frames[(size_t) scope.startIndex1] = cur;
        else if (scope.blockSize2 > 0)  frames[(size_t) scope.startIndex2] = cur;
    }

    clearAccumulators();
}

void Analyzer::endBlock() noexcept
{
    publishedWritten.store (written, std::memory_order_release);
}

int Analyzer::pullFrames (AnalysisFrame* dest, int maxFrames) noexcept
{
    const int n = std::min (maxFrames, fifo.getNumReady());
    if (n <= 0)
        return 0;

    const auto scope = fifo.read (n);
    int k = 0;
    for (int i = 0; i < scope.blockSize1; ++i) dest[k++] = frames[(size_t) (scope.startIndex1 + i)];
    for (int i = 0; i < scope.blockSize2; ++i) dest[k++] = frames[(size_t) (scope.startIndex2 + i)];
    return k;
}

bool Analyzer::copyLowBandHistory (std::vector<float>& left, std::vector<float>& right,
                                   int maxSamples, double& sampleRateOut) const
{
    const juce::SpinLock::ScopedLockType sl (ringLock);

    if (ringSize == 0)
        return false;

    const int64_t end = publishedWritten.load (std::memory_order_acquire);
    // keep a safety margin: the audio thread may be overwriting the oldest part
    const int available = (int) std::min<int64_t> (end, (int64_t) ringSize - 4096);
    const int n = std::min (available, maxSamples);

    sampleRateOut = publishedRate.load();

    if (n <= 0)
        return false;

    left.resize ((size_t) n);
    right.resize ((size_t) n);

    const int64_t start = end - n;
    for (int i = 0; i < n; ++i)
    {
        const int idx = (int) ((start + i) & ringMask);
        left [(size_t) i] = ringL[(size_t) idx].load (std::memory_order_relaxed);
        right[(size_t) i] = ringR[(size_t) idx].load (std::memory_order_relaxed);
    }
    return true;
}
} // namespace monofix
