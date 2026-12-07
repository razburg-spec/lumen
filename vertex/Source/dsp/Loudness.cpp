#include "Loudness.h"

namespace vtx
{
    namespace
    {
        int binOf (float lufs) { return juce::jlimit (0, 799, (int) std::floor ((lufs + 70.0f) * 10.0f)); }
        float lufsOfBin (int b) { return -70.0f + ((float) b + 0.5f) * 0.1f; }
    }

    void LoudnessMeter::prepare (double sampleRate, int numChannels)
    {
        fs = sampleRate;
        channels = juce::jlimit (1, maxChannels, numChannels);
        weighted = false;

        // K-weighting (BS.1770-4) for any sample rate: high shelf (head) + RLB high-pass.
        {
            const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
            const double K = std::tan (juce::MathConstants<double>::pi * f0 / fs);
            const double Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
            const double a0 = 1.0 + K / Q + K * K;
            for (auto& s : shelf)
            {
                s.b0 = (Vh + Vb * K / Q + K * K) / a0;
                s.b1 = 2.0 * (K * K - Vh) / a0;
                s.b2 = (Vh - Vb * K / Q + K * K) / a0;
                s.a1 = 2.0 * (K * K - 1.0) / a0;
                s.a2 = (1.0 - K / Q + K * K) / a0;
            }
        }
        {
            const double f0 = 38.13547087602444, Q = 0.5003270373238773;
            const double K = std::tan (juce::MathConstants<double>::pi * f0 / fs);
            const double a0 = 1.0 + K / Q + K * K;
            for (auto& h : highpass)
            {
                h.b0 = 1.0; h.b1 = -2.0; h.b2 = 1.0;
                h.a1 = 2.0 * (K * K - 1.0) / a0;
                h.a2 = (1.0 - K / Q + K * K) / a0;
            }
        }
        subLen = juce::jmax (1, (int) std::round (fs * 0.1));
        reset();
    }

    void LoudnessMeter::reset()
    {
        for (auto& s : shelf) s.reset();
        for (auto& h : highpass) h.reset();
        subPos = 0; subSum = 0.0;
        subs.fill (0.0); subCount = 0; subIndex = 0;
        momEnergy.fill (0.0); stEnergy.fill (0.0);
        momCount.fill (0); stCount.fill (0);
        sinceIntegrated = 0;
        mom = -100.0f; st = -100.0f; integ = -100.0f; lra = 0.0f; seconds = 0.0;
    }

    void LoudnessMeter::process (const float* const* ch, int numChannels, int numSamples)
    {
        const int nc = juce::jmin (numChannels, channels);
        for (int i = 0; i < numSamples; ++i)
        {
            double e = 0.0;
            if (weighted)
            {
                for (int c = 0; c < nc; ++c)
                {
                    const double y = highpass[c].process (shelf[c].process ((double) ch[c][i]));
                    e += (double) weights[(size_t) c] * y * y;
                }
            }
            else
            {
                for (int c = 0; c < nc; ++c)
                {
                    const double y = highpass[c].process (shelf[c].process ((double) ch[c][i]));
                    e += y * y;   // L and R weigh 1.0
                }
            }
            if (nc == 1)
                e *= 2.0;     // a mono track plays on both speakers
            subSum += e;
            if (++subPos >= subLen)
                finishSubBlock();
        }
    }

    void LoudnessMeter::finishSubBlock()
    {
        subs[(size_t) subIndex] = subSum / (double) subLen;
        subIndex = (subIndex + 1) % (int) subs.size();
        subCount = juce::jmin (subCount + 1, (int) subs.size());
        subSum = 0.0;
        subPos = 0;
        seconds = seconds.load() + 0.1;

        auto meanOfLast = [this] (int n)
        {
            double s = 0.0;
            for (int k = 1; k <= n; ++k)
                s += subs[(size_t) ((subIndex - k + (int) subs.size()) % (int) subs.size())];
            return s / (double) n;
        };

        if (subCount >= 4)
        {
            const double m = meanOfLast (4);
            const float l = toLufs (m);
            mom = l;
            if (l > -70.0f)
            {
                const int b = binOf (l);
                momEnergy[(size_t) b] += m;
                ++momCount[(size_t) b];
            }
        }
        if (subCount >= 4)
        {
            const double m = meanOfLast (subCount);   // grows to 3 s
            const float l = toLufs (m);
            st = l;
            if (subCount >= 30 && l > -70.0f)
            {
                const int b = binOf (l);
                stEnergy[(size_t) b] += m;
                ++stCount[(size_t) b];
            }
        }
        if (++sinceIntegrated >= 5)   // twice a second is plenty for a display
        {
            sinceIntegrated = 0;
            updateIntegrated();
        }
    }

    void LoudnessMeter::updateIntegrated()
    {
        // Integrated: absolute gate -70 LUFS, then relative gate 10 LU under the gated mean.
        double e = 0.0; int n = 0;
        for (int b = 0; b < bins; ++b) { e += momEnergy[(size_t) b]; n += momCount[(size_t) b]; }
        if (n > 0)
        {
            const float gate = toLufs (e / n) - 10.0f;
            double e2 = 0.0; int n2 = 0;
            for (int b = binOf (gate); b < bins; ++b)
                if (lufsOfBin (b) >= gate) { e2 += momEnergy[(size_t) b]; n2 += momCount[(size_t) b]; }
            integ = n2 > 0 ? toLufs (e2 / n2) : -100.0f;
        }

        // Loudness range: short-term values, relative gate 20 LU, 10th to 95th percentile.
        double se = 0.0; int sn = 0;
        for (int b = 0; b < bins; ++b) { se += stEnergy[(size_t) b]; sn += stCount[(size_t) b]; }
        if (sn > 0)
        {
            const float gate = toLufs (se / sn) - 20.0f;
            int total = 0;
            const int first = binOf (gate);
            for (int b = first; b < bins; ++b) total += stCount[(size_t) b];
            if (total > 1)
            {
                int acc = 0; float lo = 0.0f, hi = 0.0f; bool haveLo = false;
                for (int b = first; b < bins; ++b)
                {
                    acc += stCount[(size_t) b];
                    if (! haveLo && acc >= (int) std::ceil (0.10 * total)) { lo = lufsOfBin (b); haveLo = true; }
                    if (acc >= (int) std::ceil (0.95 * total)) { hi = lufsOfBin (b); break; }
                }
                lra = juce::jmax (0.0f, hi - lo);
            }
        }
    }
}
