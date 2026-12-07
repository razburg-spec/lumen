#pragma once
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>

// Measurement building blocks following ITU-R BS.1770-4 and EBU Tech 3341 / 3342:
//   TruePeakDetector : 4x polyphase interpolation (the Annex 2 filter, 12 taps per phase).
//   LoudnessMeter    : K-weighting, momentary (400 ms), short-term (3 s), gated integrated
//                      loudness and loudness range (LRA).
namespace vtx
{
    // Max |x| of one channel over the interval between the samples 5 and 6 behind the newest
    // input, including the inter-sample peaks a 4x reconstruction shows there.
    class TruePeakDetector
    {
    public:
        static constexpr int delay = 6;   // samples between the newest input and the measured interval

        void reset() { hist.fill (0.0f); pos = 0; }

        float push (float x)
        {
            pos = (pos + 1) & 15;
            hist[(size_t) pos] = x;
            float peak = std::max (std::abs (at (5)), std::abs (at (6)));
            for (int ph = 0; ph < 4; ++ph)
            {
                float s = 0.0f;
                for (int k = 0; k < 12; ++k)
                    s += coefficients()[(size_t) ph][(size_t) k] * at (k);
                peak = std::max (peak, std::abs (s));
            }
            return peak;
        }

        // Sample peak of the same interval (for the sample-peak ceiling, aligned with push()).
        float samplePeak() const { return std::max (std::abs (at (5)), std::abs (at (6))); }

        // The interpolation filter of ITU-R BS.1770-4, Annex 2 (48 taps, 4 phases).
        static const std::array<std::array<float, 12>, 4>& coefficients()
        {
            static const std::array<std::array<float, 12>, 4> c {{
                {{  0.0017089843750f,  0.0109863281250f, -0.0196533203125f,  0.0332031250000f, -0.0594482421875f,  0.1373291015625f,
                    0.9721679687500f, -0.1022949218750f,  0.0476074218750f, -0.0266113281250f,  0.0148925781250f, -0.0083007812500f }},
                {{ -0.0291748046875f,  0.0292968750000f, -0.0517578125000f,  0.0891113281250f, -0.1665039062500f,  0.4650878906250f,
                    0.7797851562500f, -0.2003173828125f,  0.1015625000000f, -0.0582275390625f,  0.0330810546875f, -0.0189208984375f }},
                {{ -0.0189208984375f,  0.0330810546875f, -0.0582275390625f,  0.1015625000000f, -0.2003173828125f,  0.7797851562500f,
                    0.4650878906250f, -0.1665039062500f,  0.0891113281250f, -0.0517578125000f,  0.0292968750000f, -0.0291748046875f }},
                {{ -0.0083007812500f,  0.0148925781250f, -0.0266113281250f,  0.0476074218750f, -0.1022949218750f,  0.9721679687500f,
                    0.1373291015625f, -0.0594482421875f,  0.0332031250000f, -0.0196533203125f,  0.0109863281250f,  0.0017089843750f }}
            }};
            return c;
        }

    private:
        float at (int back) const { return hist[(size_t) ((pos - back) & 15)]; }
        std::array<float, 16> hist {};
        int pos = 0;
    };

    // Direct-form biquad in double precision (the K-weighting filters sit very low in frequency).
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        double process (double x)
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
        void reset() { z1 = z2 = 0; }
    };

    class LoudnessMeter
    {
    public:
        void prepare (double sampleRate, int numChannels);
        void reset();
        void process (const float* const* ch, int numChannels, int numSamples);
        // Per-channel BS.1770 weights (1.41 surrounds, 0 LFE) for more than two channels.
        // Mono and stereo keep the default (1.0, and a mono track counted on both speakers).
        void setWeights (const float* w, int numChannels)
        {
            for (int c = 0; c < maxChannels; ++c)
                weights[(size_t) c] = c < numChannels ? w[c] : 0.0f;
            weighted = true;
        }
        static constexpr int maxChannels = 16;

        // LUFS (or -100 when there is nothing to show). Safe to call from any thread.
        float momentary() const    { return mom.load(); }
        float shortTerm() const    { return st.load(); }
        float integrated() const   { return integ.load(); }
        float range() const        { return lra.load(); }
        double measuredSeconds() const { return seconds.load(); }

        static float toLufs (double meanSquare) { return meanSquare > 1e-12 ? (float) (-0.691 + 10.0 * std::log10 (meanSquare)) : -100.0f; }

    private:
        void finishSubBlock();
        void updateIntegrated();

        double fs = 48000.0;
        int channels = 2;
        Biquad shelf[maxChannels], highpass[maxChannels];
        std::array<float, maxChannels> weights {};
        bool weighted = false;
        int subLen = 4800, subPos = 0;
        double subSum = 0.0;

        std::array<double, 30> subs {};   // the last 3 s of 100 ms mean squares
        int subCount = 0, subIndex = 0;

        // Histograms of gated blocks (0.1 LU bins, -70 .. +10 LUFS): count and summed energy.
        static constexpr int bins = 800;
        std::array<double, bins> momEnergy {}, stEnergy {};
        std::array<int, bins> momCount {}, stCount {};
        int sinceIntegrated = 0;

        std::atomic<float> mom { -100.0f }, st { -100.0f }, integ { -100.0f }, lra { 0.0f };
        std::atomic<double> seconds { 0.0 };
    };
}
