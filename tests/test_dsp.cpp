#define _USE_MATH_DEFINES
// g++ -O2 -std=c++17 -I../Source tests/test_dsp.cpp ../Source/DSP/ResonanceSuppressor.cpp -o test_dsp
#include "DSP/ResonanceSuppressor.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

using namespace velour;

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; std::printf ("FAIL: " __VA_ARGS__); std::printf ("\n"); } else { std::printf ("ok:   " __VA_ARGS__); std::printf ("\n"); } } while (0)

static void run (ResonanceSuppressor& s, std::vector<float>& L, std::vector<float>& R, int block = 333)
{
    for (size_t i = 0; i < L.size(); i += (size_t) block)
    {
        const int n = (int) std::min ((size_t) block, L.size() - i);
        float* ch[2] = { L.data() + i, R.data() + i };
        s.process (ch, 2, n);
    }
}

// Goertzel-style level of a frequency in a segment (dB)
static double toneDb (const std::vector<float>& x, size_t start, size_t len, double f, double sr)
{
    double re = 0, im = 0;
    for (size_t n = 0; n < len; ++n)
    {
        const double w = 0.5 - 0.5 * std::cos (2 * M_PI * n / len);
        re += x[start + n] * w * std::cos (2 * M_PI * f * n / sr);
        im -= x[start + n] * w * std::sin (2 * M_PI * f * n / sr);
    }
    return 20 * std::log10 (2 * std::sqrt (re * re + im * im) / (len * 0.5) + 1e-12);
}

static double rmsDb (const std::vector<float>& x, size_t a, size_t b)
{
    double s = 0; for (size_t i = a; i < b; ++i) s += x[i] * x[i];
    return 10 * std::log10 (s / (b - a) + 1e-20);
}

int main()
{
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        std::printf ("\n== %.0f Hz ==\n", sr);
        ResonanceSuppressor s;
        s.prepare (sr, 2);
        const int lat = s.getLatencySamples();
        std::printf ("fft %d, latency %d samples (%.1f ms)\n", s.getFftSize(), lat, 1000.0 * lat / sr);

        std::mt19937 rng (1);
        std::normal_distribution<float> nd (0.0f, 0.1f);
        const size_t N = (size_t) (sr * 3);

        // 1. null test (amount 0) -> pure delay
        {
            SuppressorParams p; p.amount = 0.0f; s.setParams (p); s.reset();
            std::vector<float> L (N), R (N);
            for (size_t i = 0; i < N; ++i) { L[i] = nd (rng); R[i] = nd (rng); }
            auto dryL = L;
            run (s, L, R);
            double err = 0;
            for (size_t i = (size_t) lat + 4096; i < N; ++i) err = std::max (err, (double) std::abs (L[i] - dryL[i - (size_t) lat]));
            CHECK (err < 1e-4, "null test: output == input delayed by reported latency (max err %.2e)", err);
        }

        // 2. resonance: noise + loud 3.1 kHz tone
        {
            SuppressorParams p; p.amount = 1.0f; p.focus = 0.3f; s.setParams (p); s.reset();
            std::vector<float> L (N), R (N);
            for (size_t i = 0; i < N; ++i)
            {
                const float tone = 0.3f * std::sin (2.0f * (float) M_PI * 3100.0f * (float) i / (float) sr);
                L[i] = nd (rng) * 0.3f + tone; R[i] = nd (rng) * 0.3f + tone;
            }
            auto dryL = L;
            run (s, L, R);
            const size_t a = N / 2, len = 16384;
            const double before = toneDb (dryL, a - (size_t) lat, len, 3100, sr);
            const double after  = toneDb (L, a, len, 3100, sr);
            const double nb = toneDb (dryL, a - (size_t) lat, len, 9000, sr);
            const double na = toneDb (L, a, len, 9000, sr);
            std::printf ("      tone %.1f -> %.1f dB ; noise@9k %.1f -> %.1f dB ; max GR meter %.1f dB\n",
                         before, after, nb, na, s.meterMaxReductionDb.load());
            CHECK (before - after > 8.0, "resonance at 3.1 kHz reduced by %.1f dB", before - after);
            CHECK (std::abs (nb - na) < 3.0, "broadband content untouched (%.1f dB change)", na - nb);

            // 2b. tone outside band (Hi limit 2 kHz) must not be touched
            p.hiHz = 2000.0f; p.loHz = 100.0f; s.setParams (p); s.reset();
            L = dryL; R = dryL;
            run (s, L, R);
            const double outBand = toneDb (L, a, len, 3100, sr);
            CHECK (std::abs (before - outBand) < 1.5, "tone outside Lo/Hi limits untouched (%.1f dB change)", outBand - before);
        }

        // 3. lookahead: tone burst after silence, measure first 2 ms of the burst at the output
        auto onsetDb = [&] (float lookMs)
        {
            SuppressorParams p; p.amount = 1.0f; p.focus = 0.2f; p.attackMs = 1.0f; p.lookaheadMs = lookMs;
            s.setParams (p); s.reset();
            std::vector<float> L (N, 0.0f), R (N, 0.0f);
            const size_t on = (size_t) sr;
            std::mt19937 r2 (7); std::normal_distribution<float> n2 (0.0f, 0.02f);
            for (size_t i = 0; i < N; ++i)
            {
                L[i] = n2 (r2);
                if (i >= on) L[i] += 0.5f * std::sin (2.0f * (float) M_PI * 4000.0f * (float) (i - on) / (float) sr);
                R[i] = L[i];
            }
            auto dry = L;
            run (s, L, R);
            // 2..6 ms after the onset (the exact onset sample is smeared by the STFT window)
            const size_t d0 = on + (size_t) (0.002 * sr), w = (size_t) (0.004 * sr);
            return rmsDb (L, d0 + (size_t) lat, d0 + (size_t) lat + w) - rmsDb (dry, d0, d0 + w);
        };
        const double noLook = onsetDb (0.0f), look = onsetDb (20.0f);
        std::printf ("      onset change: lookahead 0 ms %.1f dB, 20 ms %.1f dB\n", noLook, look);
        CHECK (look < noLook - 2.5, "lookahead catches the transient before it plays (%.1f dB better)", noLook - look);

        // 4. delta + wet == dry
        {
            std::vector<float> src (N);
            for (size_t i = 0; i < N; ++i) src[i] = nd (rng) * 0.3f + 0.3f * std::sin (2.0f * (float) M_PI * 2500.0f * (float) i / (float) sr);
            SuppressorParams p; p.amount = 1.0f;
            s.setParams (p); s.reset(); auto wL = src, wR = src; run (s, wL, wR);
            p.delta = true; s.setParams (p); s.reset(); auto dL = src, dR = src; run (s, dL, dR);
            double err = 0;
            for (size_t i = (size_t) lat + 4096; i < N; ++i) err = std::max (err, (double) std::abs (wL[i] + dL[i] - src[i - (size_t) lat]));
            CHECK (err < 1e-4, "delta + processed == dry (max err %.2e)", err);
        }

        // 5. CPU
        {
            SuppressorParams p; s.setParams (p); s.reset();
            std::vector<float> L ((size_t) sr * 10), R ((size_t) sr * 10);
            for (size_t i = 0; i < L.size(); ++i) { L[i] = nd (rng); R[i] = nd (rng); }
            auto t0 = std::chrono::steady_clock::now();
            run (s, L, R, 256);
            const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
            std::printf ("      CPU: 10 s stereo in %.3f s (%.2f %% of one core)\n", secs, secs * 10.0);
        }
    }

    std::printf ("\n%s (%d failure%s)\n", failures ? "FAILED" : "ALL PASSED", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
