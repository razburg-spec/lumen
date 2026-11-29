#pragma once
#include <vector>
#include <cmath>
#include <algorithm>
#include <array>

namespace vtx
{
    // Look-ahead gain envelope working on gain reduction in dB (>= 0).
    //
    // Each request r(k) is the reduction sample k needs. The audio is delayed by `delay` samples;
    // the envelope reaches every request in time, so no sample ever passes with less reduction
    // than it asked for:
    //   hold   : running max over `delay + 1 + extraHold` requests
    //   release: exponential return towards 0 dB (manual, or dual program-dependent "auto")
    //   smooth : one moving average (linear ramp) or two (soft S-shaped curve) spanning `delay`
    // Moving averages of values that are all >= r(k) stay >= r(k), which is what makes the
    // smoothing safe. With delay 0 the envelope follows the requests instantly.
    class LookaheadEnvelope
    {
    public:
        void configure (int delaySamples, bool soft, int extraHold = 0)
        {
            delay = std::max (0, delaySamples);
            softShape = soft && delay >= 2;
            avgLen = softShape ? delay / 2 + 1 : delay + 1;
            holdLen = delay + 1 + std::max (0, extraHold);
            holdBuf.assign ((size_t) holdLen, 0.0f);
            dequeIdx.assign ((size_t) holdLen + 1, 0);
            box1.assign ((size_t) avgLen, 0.0f);
            box2.assign ((size_t) avgLen, 0.0f);
            reset();
        }

        void reset()
        {
            std::fill (holdBuf.begin(), holdBuf.end(), 0.0f);
            std::fill (box1.begin(), box1.end(), 0.0f);
            std::fill (box2.begin(), box2.end(), 0.0f);
            head = tail = 0; t = 0;
            sum1 = sum2 = 0.0;
            p1 = p2 = 0;
            rel = fast = slow = 0.0f;
        }

        // Release coefficients per sample. auto: `slowAttack` is the averaging time of the slow stage.
        void setRelease (float releaseSamples, bool automatic, float slowAttackSamples = 0.0f)
        {
            autoMode = automatic;
            if (automatic)
            {
                fastDecay = std::exp (-1.0f / std::max (1.0f, releaseSamples * 0.35f));
                slowDecay = std::exp (-1.0f / std::max (1.0f, releaseSamples * 2.5f));
                slowAttack = 1.0f - std::exp (-1.0f / std::max (1.0f, slowAttackSamples));
            }
            else
                fastDecay = std::exp (-1.0f / std::max (1.0f, releaseSamples));
        }

        int getDelay() const { return delay; }

        // Push the next request; returns the reduction (dB) for the sample `delay` steps back.
        float process (float request)
        {
            // Running max over the last holdLen requests (monotonic deque on a ring).
            const int n = (int) holdLen;
            holdBuf[(size_t) (t % n)] = request;
            while (head != tail && holdBuf[(size_t) (dequeIdx[(size_t) back()] % n)] <= request)
                tail = dec (tail);
            dequeIdx[(size_t) tail] = t;
            tail = inc (tail);
            while (dequeIdx[(size_t) head] <= t - n)
                head = inc (head);
            const float held = holdBuf[(size_t) (dequeIdx[(size_t) head] % n)];
            ++t;

            float r;
            if (autoMode)
            {
                fast = std::max (held, fast * fastDecay);
                slow = held > slow ? slow + (held - slow) * slowAttack : slow * slowDecay;
                r = std::max (fast, slow);
            }
            else
                r = rel = std::max (held, rel * fastDecay);

            r = average (box1, sum1, p1, r);
            if (softShape)
                r = average (box2, sum2, p2, r);
            return r;
        }

    private:
        float average (std::vector<float>& box, double& sum, int& pos, float x)
        {
            sum += (double) x - (double) box[(size_t) pos];
            box[(size_t) pos] = x;
            pos = (pos + 1) % (int) box.size();
            return (float) std::max (0.0, sum / (double) box.size());
        }
        int inc (int i) const { return (i + 1) % (int) dequeIdx.size(); }
        int dec (int i) const { return (i - 1 + (int) dequeIdx.size()) % (int) dequeIdx.size(); }
        int back() const { return dec (tail); }

        int delay = 0, avgLen = 1;
        size_t holdLen = 1;
        bool softShape = false, autoMode = false;
        std::vector<float> holdBuf, box1, box2;
        std::vector<long long> dequeIdx;
        int head = 0, tail = 0, p1 = 0, p2 = 0;
        long long t = 0;
        double sum1 = 0.0, sum2 = 0.0;
        float rel = 0.0f, fast = 0.0f, slow = 0.0f;
        float fastDecay = 0.99f, slowDecay = 0.999f, slowAttack = 0.001f;
    };

    // Plain delay line for one channel.
    class Delay
    {
    public:
        void setLength (int samples) { buf.assign ((size_t) std::max (1, samples + 1), 0.0f); len = samples; pos = 0; }
        void reset() { std::fill (buf.begin(), buf.end(), 0.0f); pos = 0; }
        float process (float x)
        {
            if (len == 0) return x;
            buf[(size_t) pos] = x;
            pos = (pos + 1) % (int) buf.size();
            return buf[(size_t) ((pos + (int) buf.size() - 1 - len + (int) buf.size()) % (int) buf.size())];
        }
    private:
        std::vector<float> buf { 0.0f };
        int len = 0, pos = 0;
    };
}

namespace vtx
{
    // Linear-phase low-pass: three cascaded moving averages of odd length M (a near-Gaussian
    // response, -3 dB at about 0.264 fs / M). Delay: 3 (M - 1) / 2 samples. x minus the delayed
    // input gives a perfectly complementary, phase-aligned high band.
    class BoxLowpass3
    {
    public:
        static int lengthFor (double fs, double hz)
        {
            int m = (int) std::round (0.264 * fs / std::max (1.0, hz));
            return std::max (1, m | 1);
        }
        void setLength (int m)
        {
            len = std::max (1, m | 1);
            for (auto& b : bufs) b.assign ((size_t) len, 0.0);
            reset();
        }
        int delay() const { return 3 * (len - 1) / 2; }
        void reset()
        {
            for (auto& b : bufs) std::fill (b.begin(), b.end(), 0.0);
            sums[0] = sums[1] = sums[2] = 0.0;
            pos = 0;
        }
        float process (float x)
        {
            double v = x;
            for (int s = 0; s < 3; ++s)
            {
                auto& b = bufs[(size_t) s];
                sums[s] += v - b[(size_t) pos];
                b[(size_t) pos] = v;
                v = sums[s] / (double) len;
            }
            pos = (pos + 1) % len;
            return (float) v;
        }
    private:
        std::array<std::vector<double>, 3> bufs;
        double sums[3] {};
        int len = 1, pos = 0;
    };
}
