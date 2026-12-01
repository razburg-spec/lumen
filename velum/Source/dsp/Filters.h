#pragma once
#include <cmath>
#include <vector>
#include <juce_core/juce_core.h>

// Small DSP building blocks for Velum.
namespace velum
{
    inline float dbToGain (float db) { return std::pow (10.0f, db * 0.05f); }
    inline float powerToDb (float p) { return 10.0f * std::log10 (p + 1.0e-20f); }

    // Transposed direct form II biquad (RBJ cookbook coefficients).
    struct Biquad
    {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

        float process (float x)
        {
            const float y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
        void reset() { z1 = z2 = 0.0f; }

        // Band-pass, 0 dB peak gain at fc. Bandwidth in octaves.
        void setBandPass (double sr, double fc, double octaves)
        {
            const double w0 = 2.0 * juce::MathConstants<double>::pi * juce::jlimit (10.0, sr * 0.49, fc) / sr;
            const double sw = std::sin (w0);
            const double alpha = sw * std::sinh (std::log (2.0) / 2.0 * octaves * w0 / sw);
            const double a0 = 1.0 + alpha;
            b0 = (float) (alpha / a0); b1 = 0.0f; b2 = (float) (-alpha / a0);
            a1 = (float) (-2.0 * std::cos (w0) / a0); a2 = (float) ((1.0 - alpha) / a0);
        }

        void setHighPass (double sr, double fc, double q = 0.7071)
        {
            const double w0 = 2.0 * juce::MathConstants<double>::pi * juce::jlimit (10.0, sr * 0.49, fc) / sr;
            const double cw = std::cos (w0), alpha = std::sin (w0) / (2.0 * q), a0 = 1.0 + alpha;
            b0 = (float) ((1.0 + cw) / 2.0 / a0); b1 = (float) (-(1.0 + cw) / a0); b2 = b0;
            a1 = (float) (-2.0 * cw / a0); a2 = (float) ((1.0 - alpha) / a0);
        }
    };

    // One-pole power envelope with separate attack and release.
    struct Envelope
    {
        float att = 0.0f, rel = 0.0f, value = 0.0f;
        void set (double sr, double attackMs, double releaseMs)
        {
            att = (float) std::exp (-1.0 / (0.001 * attackMs * sr));
            rel = (float) std::exp (-1.0 / (0.001 * releaseMs * sr));
        }
        float process (float x)
        {
            const float c = x > value ? att : rel;
            value = x + c * (value - x);
            return value;
        }
    };

    // Integer delay line (power-of-two ring).
    struct Delay
    {
        std::vector<float> buf;
        int mask = 0, pos = 0;
        void prepare (int maxDelay)
        {
            int n = 1;
            while (n < maxDelay + 2) n <<= 1;
            buf.assign ((size_t) n, 0.0f);
            mask = n - 1;
            pos = 0;
        }
        void reset() { std::fill (buf.begin(), buf.end(), 0.0f); }
        // Write one sample, then read taps relative to it (tap(0) = the sample just written).
        void push (float x) { pos = (pos + 1) & mask; buf[(size_t) pos] = x; }
        float tap (int delay) const { return buf[(size_t) ((pos - delay) & mask)]; }
    };

    // Linear-phase FIR band-pass (windowed sinc) with a doubled ring for a contiguous dot product.
    struct LinearBand
    {
        std::vector<float> taps, ring;
        int n = 0, pos = 0;
        double designedFc = 0.0, designedOct = 0.0;

        void prepare (int numTaps)
        {
            n = numTaps;
            taps.assign ((size_t) n, 0.0f);
            ring.assign ((size_t) n * 2, 0.0f);
            pos = 0;
            designedFc = designedOct = 0.0;
        }
        void reset() { std::fill (ring.begin(), ring.end(), 0.0f); }

        void design (double sr, double fc, double octaves)
        {
            if (std::abs (fc - designedFc) < fc * 0.005 && std::abs (octaves - designedOct) < 0.01)
                return;
            designedFc = fc; designedOct = octaves;
            const double lo = fc * std::pow (2.0, -octaves * 0.5) / sr, hi = juce::jmin (0.49, fc * std::pow (2.0, octaves * 0.5) / sr);
            const int m = (n - 1) / 2;
            double norm = 0.0, normIm = 0.0;
            const double wc = 2.0 * juce::MathConstants<double>::pi * fc / sr;
            for (int i = 0; i < n; ++i)
            {
                const int k = i - m;
                const double t = k;
                const double h = k == 0 ? 2.0 * (hi - lo)
                                        : (std::sin (2.0 * juce::MathConstants<double>::pi * hi * t) - std::sin (2.0 * juce::MathConstants<double>::pi * lo * t))
                                              / (juce::MathConstants<double>::pi * t);
                const double w = 0.42 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * i / (n - 1))
                                 + 0.08 * std::cos (4.0 * juce::MathConstants<double>::pi * i / (n - 1));   // Blackman
                taps[(size_t) i] = (float) (h * w);
                norm += h * w * std::cos (wc * t);
                normIm += h * w * std::sin (wc * t);
            }
            const double g = std::sqrt (norm * norm + normIm * normIm);
            if (g > 1.0e-9)
                for (auto& t : taps) t = (float) (t / g);
        }

        float process (float x)
        {
            ring[(size_t) pos] = x;
            ring[(size_t) (pos + n)] = x;
            pos = pos + 1 == n ? 0 : pos + 1;
            // ring[pos .. pos+n-1] holds the last n samples, oldest first; taps are symmetric.
            const float* r = ring.data() + pos;
            const float* h = taps.data();
            float acc = 0.0f;
            for (int i = 0; i < n; ++i)
                acc += r[i] * h[i];
            return acc;
        }
    };
}
