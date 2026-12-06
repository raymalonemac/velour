// Velour — lookahead spectral resonance suppressor (JUCE-free DSP core)
//
// How it works
//  1. STFT (sqrt-Hann, 87.5 % overlap). Each new frame is analysed as soon as it
//     arrives, but it is only resynthesised `maxLookFrames` frames later. Those
//     frames in between are the "future" the detector can see before the playhead.
//  2. Per bin, the level is compared to a smooth spectral envelope (constant-Q
//     moving average, width = Spread). Anything poking above the envelope by more
//     than the Focus threshold is a resonance; Amount sets how much of it goes.
//  3. Lookahead: the reduction applied to a frame is the max of the targets of that
//     frame and the next K frames (K from the Lookahead knob), so the cut is already
//     in place when a harsh transient reaches the output. Attack/Release smooth it.
//  4. Latency is constant (max lookahead), so changing Lookahead never re-reports
//     latency to the host.

#include "ResonanceSuppressor.h"
#include <algorithm>

namespace velour
{

static constexpr float kPi = 3.14159265358979323846f;

void ResonanceSuppressor::prepare (double sampleRate, int numChannels)
{
    sr    = sampleRate > 0 ? sampleRate : 48000.0;
    numCh = std::max (1, std::min (2, numChannels));

    fftSize = sr <= 52000.0 ? 1024 : (sr <= 104000.0 ? 2048 : 4096);
    order   = (int) std::lround (std::log2 ((double) fftSize));
    hop     = fftSize / 8;
    numBins = fftSize / 2 + 1;

    maxLookFrames = (int) std::ceil (kMaxLookaheadMs * 0.001 * sr / hop);
    ringSize      = maxLookFrames + 1;
    latency       = fftSize + maxLookFrames * hop;

    window.resize ((size_t) fftSize);
    double wsum = 0.0;
    for (int n = 0; n < fftSize; ++n)
    {
        const double hann = 0.5 - 0.5 * std::cos (2.0 * 3.14159265358979323846 * n / fftSize);
        window[(size_t) n] = (float) std::sqrt (hann);
        wsum += window[(size_t) n];
    }
    // sqrt-Hann * sqrt-Hann = Hann ; sum of Hann at hop N/8 = 4
    olaScale  = (float) (2.0 * hop / fftSize);
    powerNorm = (float) std::pow (2.0 / wsum, 2.0); // full-scale sine ~ 0 dB

    twiddles.resize ((size_t) fftSize / 2);
    for (int k = 0; k < fftSize / 2; ++k)
        twiddles[(size_t) k] = std::polar (1.0f, -2.0f * kPi * (float) k / (float) fftSize);

    bitrev.resize ((size_t) fftSize);
    for (int i = 0; i < fftSize; ++i)
    {
        int r = 0;
        for (int b = 0; b < order; ++b)
            if (i & (1 << b)) r |= 1 << (order - 1 - b);
        bitrev[(size_t) i] = r;
    }

    inFifo.assign  ((size_t) numCh, std::vector<float> ((size_t) fftSize, 0.0f));
    outAccum.assign ((size_t) numCh, std::vector<float> ((size_t) fftSize, 0.0f));
    outFifo.assign ((size_t) numCh, std::vector<float> ((size_t) hop, 0.0f));
    work.assign ((size_t) fftSize, {});

    specRing.assign ((size_t) ringSize,
                     std::vector<std::vector<std::complex<float>>> ((size_t) numCh,
                         std::vector<std::complex<float>> ((size_t) numBins)));
    targetRing.assign ((size_t) ringSize, std::vector<float> ((size_t) numBins, 0.0f));

    stateDb.assign  ((size_t) numBins, 0.0f);
    scratchA.assign ((size_t) numBins, 0.0f);
    scratchB.assign ((size_t) numBins, 0.0f);
    prefix.assign   ((size_t) numBins + 1, 0.0f);

    binHz.resize ((size_t) numBins);
    for (int b = 0; b < numBins; ++b)
        binHz[(size_t) b] = (float) (b * sr / fftSize);

    reset();
}

void ResonanceSuppressor::reset()
{
    for (auto& v : inFifo)   std::fill (v.begin(), v.end(), 0.0f);
    for (auto& v : outAccum) std::fill (v.begin(), v.end(), 0.0f);
    for (auto& v : outFifo)  std::fill (v.begin(), v.end(), 0.0f);
    for (auto& slot : specRing)
        for (auto& ch : slot) std::fill (ch.begin(), ch.end(), std::complex<float> {});
    for (auto& t : targetRing) std::fill (t.begin(), t.end(), 0.0f);
    std::fill (stateDb.begin(), stateDb.end(), 0.0f);

    hopCount = 0;
    ringWrite = 0;
    framesSeen = 0;
    bypassMix = params.bypass ? 1.0f : 0.0f;

    for (int b = 0; b < kMaxBins; ++b)
    {
        meterInputDb[b].store (-120.0f, std::memory_order_relaxed);
        meterReductionDb[b].store (0.0f, std::memory_order_relaxed);
    }
    meterNumBins.store (numBins);
    meterMaxReductionDb.store (0.0f);
}

void ResonanceSuppressor::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    const int chans = std::min (numChannels, numCh);
    int i = 0;

    while (i < numSamples)
    {
        const int n = std::min (hop - hopCount, numSamples - i);

        for (int ch = 0; ch < chans; ++ch)
        {
            float* x   = channels[ch] + i;
            float* in  = inFifo[(size_t) ch].data() + (fftSize - hop + hopCount);
            const float* out = outFifo[(size_t) ch].data() + hopCount;

            for (int k = 0; k < n; ++k)
            {
                in[k] = x[k];
                x[k]  = out[k];
            }
        }

        hopCount += n;
        i += n;

        if (hopCount == hop)
        {
            processFrame();
            hopCount = 0;
        }
    }
}

void ResonanceSuppressor::processFrame() noexcept
{
    const int slot = ringWrite;

    // ---- 1. analyse the newest frame ---------------------------------------
    for (int ch = 0; ch < numCh; ++ch)
    {
        const auto& in = inFifo[(size_t) ch];
        for (int n = 0; n < fftSize; ++n)
            work[(size_t) n] = { in[(size_t) n] * window[(size_t) n], 0.0f };

        fft (work.data(), false);
        std::copy (work.begin(), work.begin() + numBins, specRing[(size_t) slot][(size_t) ch].begin());

        auto& v = inFifo[(size_t) ch];
        std::move (v.begin() + hop, v.end(), v.begin());
        std::fill (v.end() - hop, v.end(), 0.0f);
    }

    computeTargetReduction (targetRing[(size_t) slot].data());

    // ---- 2. pick the frame that leaves now (oldest in the ring) ------------
    const int outSlot = (slot + 1) % ringSize;
    const int K = std::clamp ((int) std::lround (params.lookaheadMs * 0.001 * sr / hop), 0, maxLookFrames);

    const float aA = 1.0f - std::exp (-(float) hop / (std::max (0.1f, params.attackMs)  * 0.001f * (float) sr));
    const float aR = 1.0f - std::exp (-(float) hop / (std::max (1.0f, params.releaseMs) * 0.001f * (float) sr));

    for (int b = 0; b < numBins; ++b)
    {
        float t = targetRing[(size_t) outSlot][(size_t) b];
        for (int j = 1; j <= K; ++j)
            t = std::max (t, targetRing[(size_t) ((outSlot + j) % ringSize)][(size_t) b]);

        float& s = stateDb[(size_t) b];
        s += (t - s) * (t > s ? aA : aR);
    }

    // light smoothing across frequency to avoid "chirpy" artefacts
    float maxRed = 0.0f;
    for (int b = 0; b < numBins; ++b)
    {
        const float l = stateDb[(size_t) std::max (0, b - 1)];
        const float r = stateDb[(size_t) std::min (numBins - 1, b + 1)];
        const float v = 0.25f * l + 0.5f * stateDb[(size_t) b] + 0.25f * r;
        scratchB[(size_t) b] = v;
        maxRed = std::max (maxRed, v);
    }

    // ---- 3. gains (mix / delta / bypass ramp) ------------------------------
    bypassMix += ((params.bypass ? 1.0f : 0.0f) - bypassMix) * 0.35f;
    if (std::abs (bypassMix - (params.bypass ? 1.0f : 0.0f)) < 1.0e-4f)
        bypassMix = params.bypass ? 1.0f : 0.0f;

    const float mix = std::clamp (params.mix, 0.0f, 1.0f);
    for (int b = 0; b < numBins; ++b)
    {
        const float g = std::pow (10.0f, -scratchB[(size_t) b] / 20.0f);
        float m = params.delta ? (1.0f - g) : (1.0f - mix * (1.0f - g));
        m = m * (1.0f - bypassMix) + bypassMix;
        scratchA[(size_t) b] = m;
    }

    // ---- 4. resynthesise and overlap-add -----------------------------------
    for (int ch = 0; ch < numCh; ++ch)
    {
        const auto& spec = specRing[(size_t) outSlot][(size_t) ch];
        for (int b = 0; b < numBins; ++b)
            work[(size_t) b] = spec[(size_t) b] * scratchA[(size_t) b];
        for (int b = 1; b < fftSize / 2; ++b)
            work[(size_t) (fftSize - b)] = std::conj (work[(size_t) b]);

        fft (work.data(), true);

        auto& acc = outAccum[(size_t) ch];
        for (int n = 0; n < fftSize; ++n)
            acc[(size_t) n] += work[(size_t) n].real() * window[(size_t) n] * olaScale;

        std::copy (acc.begin(), acc.begin() + hop, outFifo[(size_t) ch].begin());
        std::move (acc.begin() + hop, acc.end(), acc.begin());
        std::fill (acc.end() - hop, acc.end(), 0.0f);
    }

    // ---- 5. meters ----------------------------------------------------------
    for (int b = 0; b < numBins; ++b)
        meterReductionDb[b].store (scratchB[(size_t) b] * (1.0f - bypassMix), std::memory_order_relaxed);
    meterMaxReductionDb.store (maxRed * (1.0f - bypassMix), std::memory_order_relaxed);

    ringWrite = (ringWrite + 1) % ringSize;
    ++framesSeen;
}

void ResonanceSuppressor::computeTargetReduction (float* target) noexcept
{
    float* db = scratchA.data();

    // level per bin, stereo-linked (loudest channel wins)
    for (int b = 0; b < numBins; ++b)
    {
        float p = 0.0f;
        for (int ch = 0; ch < numCh; ++ch)
            p = std::max (p, std::norm (specRing[(size_t) ringWrite][(size_t) ch][(size_t) b]));
        db[b] = 10.0f * std::log10 (p * powerNorm + 1.0e-12f);
        meterInputDb[b].store (db[b], std::memory_order_relaxed);
    }

    // constant-Q moving-average envelope (prefix sums -> O(N))
    prefix[0] = 0.0f;
    for (int b = 0; b < numBins; ++b)
        prefix[(size_t) b + 1] = prefix[(size_t) b] + db[b];

    const float octaves = (1.0f / 6.0f) * std::pow (12.0f, std::clamp (params.spread, 0.0f, 1.0f));
    const float ratio   = std::pow (2.0f, octaves * 0.5f);

    const float offset = 1.5f + 10.5f * std::clamp (params.focus, 0.0f, 1.0f); // dB above envelope
    const float knee   = 3.0f;
    const float amount = std::clamp (params.amount, 0.0f, 1.0f);

    const float lo = std::max (10.0f, params.loHz);
    const float hi = std::max (lo * 1.01f, params.hiHz);

    target[0] = 0.0f;
    for (int b = 1; b < numBins; ++b)
    {
        int l = (int) std::floor ((float) b / ratio);
        int h = (int) std::ceil  ((float) b * ratio);
        l = std::max (1, std::min (l, b - 2));
        h = std::min (numBins - 1, std::max (h, b + 2));
        const float env = (prefix[(size_t) h + 1] - prefix[(size_t) l]) / (float) (h - l + 1);

        const float x = db[b] - env - offset;
        float excess = 0.0f;
        if (x >= knee)       excess = x;
        else if (x > -knee)  excess = (x + knee) * (x + knee) / (4.0f * knee);

        float red = amount * excess;
        if (db[b] < -90.0f) red = 0.0f; // ignore the noise floor

        // band limits with a half-octave cosine fade
        const float f = binHz[(size_t) b];
        float w = 1.0f;
        if (f < lo)
        {
            const float o = std::log2 (lo / f);
            w = o < 0.5f ? 0.5f + 0.5f * std::cos (kPi * o / 0.5f) : 0.0f;
        }
        else if (f > hi)
        {
            const float o = std::log2 (f / hi);
            w = o < 0.5f ? 0.5f + 0.5f * std::cos (kPi * o / 0.5f) : 0.0f;
        }

        target[b] = std::min (kMaxReductionDb, red * w);
    }
}

void ResonanceSuppressor::fft (std::complex<float>* d, bool inverse) noexcept
{
    const int N = fftSize;
    for (int i = 0; i < N; ++i)
    {
        const int j = bitrev[(size_t) i];
        if (i < j) std::swap (d[i], d[j]);
    }

    for (int len = 2; len <= N; len <<= 1)
    {
        const int half = len >> 1;
        const int step = N / len;
        for (int i = 0; i < N; i += len)
        {
            for (int k = 0; k < half; ++k)
            {
                auto w = twiddles[(size_t) (k * step)];
                if (inverse) w = std::conj (w);
                const auto u = d[i + k];
                const auto v = d[i + k + half] * w;
                d[i + k]        = u + v;
                d[i + k + half] = u - v;
            }
        }
    }

    if (inverse)
    {
        const float s = 1.0f / (float) N;
        for (int i = 0; i < N; ++i) d[i] *= s;
    }
}

} // namespace velour
