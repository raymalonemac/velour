// Velour — lookahead spectral resonance suppressor (JUCE-free DSP core)
#pragma once

#include <atomic>
#include <cmath>
#include <complex>
#include <vector>

namespace velour
{

struct SuppressorParams
{
    float loHz        = 200.0f;   // lower edge of the processed band
    float hiHz        = 16000.0f; // upper edge of the processed band
    float attackMs    = 5.0f;
    float releaseMs   = 80.0f;
    float spread      = 0.5f;     // 0..1 : width of the spectral envelope (1/6 .. 2 octaves)
    float focus       = 0.4f;     // 0..1 : selectivity (0 = broad, 1 = only sharp peaks)
    float amount      = 0.5f;     // 0..1 : how much of each resonance is removed
    float lookaheadMs = 5.0f;     // 0..kMaxLookaheadMs : how far ahead the detector looks
    float mix         = 1.0f;     // 0..1
    bool  delta       = false;    // listen to what is removed
    bool  bypass      = false;
};

class ResonanceSuppressor
{
public:
    static constexpr float kMaxLookaheadMs = 20.0f;
    static constexpr int   kMaxBins        = 4096 / 2 + 1;
    static constexpr float kMaxReductionDb = 24.0f;

    void prepare (double sampleRate, int numChannels);
    void reset();
    void setParams (const SuppressorParams& p) noexcept { params = p; }

    // In-place processing. channels: array of numChannels pointers.
    void process (float* const* channels, int numChannels, int numSamples) noexcept;

    int getLatencySamples() const noexcept { return latency; }
    int getFftSize() const noexcept { return fftSize; }
    int getNumBins() const noexcept { return numBins; }
    double getSampleRate() const noexcept { return sr; }

    // ---- metering (written on the audio thread, read by the GUI) ----
    std::atomic<int>   meterNumBins { 0 };
    std::atomic<float> meterInputDb[kMaxBins];
    std::atomic<float> meterReductionDb[kMaxBins];
    std::atomic<float> meterMaxReductionDb { 0.0f };

private:
    void processFrame() noexcept;
    void computeTargetReduction (float* targetDb) noexcept;
    void fft (std::complex<float>* data, bool inverse) noexcept;

    double sr = 48000.0;
    int numCh = 2, fftSize = 1024, hop = 128, numBins = 513, order = 10;
    int maxLookFrames = 8, latency = 0, hopCount = 0;

    std::vector<float> window;          // sqrt-Hann (analysis and synthesis)
    float olaScale = 0.25f, powerNorm = 1.0f;

    std::vector<std::complex<float>> twiddles;
    std::vector<int> bitrev;

    std::vector<std::vector<float>> inFifo, outAccum, outFifo;
    std::vector<std::complex<float>> work;

    // ring of past frames: spectra per channel, plus per-bin target reduction
    int ringSize = 9, ringWrite = 0, framesSeen = 0;
    std::vector<std::vector<std::vector<std::complex<float>>>> specRing; // [slot][ch][bin]
    std::vector<std::vector<float>> targetRing;                          // [slot][bin]

    std::vector<float> stateDb;      // smoothed reduction per bin (dB, positive)
    std::vector<float> scratchA, scratchB, prefix;
    std::vector<float> binHz;
    float bypassMix = 0.0f;          // 0 = processing, 1 = bypassed (ramped)

    SuppressorParams params;
};

} // namespace velour
