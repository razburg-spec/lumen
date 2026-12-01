#pragma once
#include <juce_dsp/juce_dsp.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <vector>

namespace Obsidian
{
    // High-resolution spectrum for the screens: a long FFT (8192 points), fractional-octave smoothing
    // on a fine logarithmic grid and gentle ballistics, so the curves come out smooth with no steps.
    class Analyzer
    {
    public:
        explicit Analyzer (int fftOrder = 13)
            : order (fftOrder), size (1 << fftOrder), fft (fftOrder),
              window ((size_t) size), data ((size_t) size * 2)
        {
            // Blackman-Harris: low side lobes, so quiet bands next to loud ones stay readable.
            for (int i = 0; i < size; ++i)
            {
                const double t = 2.0 * juce::MathConstants<double>::pi * i / (size - 1);
                window[(size_t) i] = (float) (0.35875 - 0.48829 * std::cos (t) + 0.14128 * std::cos (2 * t) - 0.01168 * std::cos (3 * t));
            }
            double sum = 0.0;
            for (auto w : window) sum += w;
            norm = (float) (2.0 / sum);
        }

        void setGrid (float lowHz, float highHz, int points, float smoothingOctaves = 1.0f / 12.0f)
        {
            lo = lowHz; hi = highHz; smoothOct = smoothingOctaves;
            freqs.resize ((size_t) points);
            levels.assign ((size_t) points, -120.0f);
            for (int i = 0; i < points; ++i)
                freqs[(size_t) i] = lo * std::pow (hi / lo, (float) i / (float) (points - 1));
        }

        // Analyse the newest `size` samples of a ring buffer (writePos = next index to be written).
        void update (const float* ring, int ringSize, int writePos, double sampleRate)
        {
            for (int i = 0; i < size; ++i)
                data[(size_t) i] = ring[(size_t) ((writePos - size + i) & (ringSize - 1))] * window[(size_t) i];
            std::fill (data.begin() + size, data.end(), 0.0f);
            fft.performFrequencyOnlyForwardTransform (data.data());

            const double binHz = sampleRate / size;
            const int maxBin = size / 2 - 1;
            const float up = 0.55f, down = 0.16f;
            const double k = std::pow (2.0, smoothOct * 0.5);
            for (size_t g = 0; g < freqs.size(); ++g)
            {
                const double f = freqs[g];
                const double b0 = juce::jlimit (0.0, (double) maxBin, f / k / binHz);
                const double b1 = juce::jlimit (0.0, (double) maxBin, f * k / binHz);
                double power;
                if (b1 - b0 < 1.0)
                {
                    // Narrower than a bin: interpolate between neighbours (cubic) instead of stepping.
                    const double x = f / binHz;
                    const int i1 = juce::jlimit (1, maxBin - 2, (int) x);
                    const double t = x - i1;
                    auto m = [this] (int i) { return (double) data[(size_t) i] * data[(size_t) i]; };
                    const double p0 = m (i1 - 1), p1 = m (i1), p2 = m (i1 + 1), p3 = m (i1 + 2);
                    power = juce::jmax (0.0, p1 + 0.5 * t * (p2 - p0 + t * (2.0 * p0 - 5.0 * p1 + 4.0 * p2 - p3 + t * (3.0 * (p1 - p2) + p3 - p0))));
                }
                else
                {
                    // Average the bins inside the band, with fractional edges.
                    double acc = 0.0, wsum = 0.0;
                    for (int i = (int) std::floor (b0); i <= (int) std::ceil (b1) && i <= maxBin; ++i)
                    {
                        const double w = juce::jmin ((double) i + 0.5, b1) - juce::jmax ((double) i - 0.5, b0);
                        if (w <= 0.0) continue;
                        acc += w * (double) data[(size_t) i] * data[(size_t) i];
                        wsum += w;
                    }
                    power = wsum > 0.0 ? acc / wsum : 0.0;
                }
                const float db = 10.0f * std::log10 ((float) power * norm * norm + 1.0e-14f);
                auto& l = levels[g];
                l += (db - l) * (db > l ? up : down);
            }
        }

        const std::vector<float>& frequencies() const { return freqs; }
        const std::vector<float>& decibels() const { return levels; }

        // Catmull-Rom spline through points: smooth curves at any zoom.
        static juce::Path smoothPath (const std::vector<juce::Point<float>>& pts)
        {
            juce::Path p;
            if (pts.size() < 2) return p;
            p.startNewSubPath (pts[0]);
            for (size_t i = 0; i + 1 < pts.size(); ++i)
            {
                const auto p0 = pts[i == 0 ? 0 : i - 1], p1 = pts[i], p2 = pts[i + 1], p3 = pts[juce::jmin (pts.size() - 1, i + 2)];
                p.cubicTo (p1 + (p2 - p0) / 6.0f, p2 - (p3 - p1) / 6.0f, p2);
            }
            return p;
        }

    private:
        int order, size;
        juce::dsp::FFT fft;
        std::vector<float> window, data, freqs, levels;
        float norm = 1.0f, lo = 20.0f, hi = 20000.0f, smoothOct = 1.0f / 12.0f;
    };
}
