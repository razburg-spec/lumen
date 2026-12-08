#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <cmath>
#include <vector>

// Host bypass that keeps time, shared by every plug-in that reports latency.
//
// JUCE's default processBlockBypassed() passes the input straight through. For a plug-in with
// latency that plays the bypassed track early by the latency (a jump in time, and combing against
// parallel tracks), and switching back on replays whatever was left inside the plug-in from before.
//
// Use (one per processor):
//   prepare():             hostBypass.prepare (sampleRate, maxBlock, numChannels);
//   processBlock():        hostBypass.begin (buffer);   ... process ...   hostBypass.end (buffer, latency, false);
//   processBlockBypassed(): runs the normal processBlock with `bypassed = true`, so the DSP keeps
//                          running on the real input (no stale state when it comes back), and the output
//                          is the input delayed by the latency. Every switch is a 10 ms crossfade.
//
// begin() also replaces non-finite input samples (NaN / Inf from a broken plug-in upstream) with 0,
// so one bad sample cannot poison filters, envelopes and feedback paths for the rest of the session.
namespace rba
{
class HostBypass
{
public:
    void prepare (double sampleRate, int maxBlock, int numChannels)
    {
        // One second of history covers every latency our plug-ins report (lookahead, oversampling,
        // linear-phase filters), plus room for one block.
        const int needed = (int) std::ceil (sampleRate) + 2 * juce::jmax (1, maxBlock) + 8;
        size = juce::nextPowerOfTwo (needed);
        mask = size - 1;
        ring.setSize (juce::jmax (1, numChannels), size, false, true, false);
        ring.clear();
        writePos = 0;
        fadeLength = juce::jmax (1, (int) std::lround (sampleRate * 0.010));
        mix = target = 0.0f;
        maxLatency = size - 2 * juce::jmax (1, maxBlock) - 8;
    }

    // Replaces NaN / Inf with 0 in every channel of a buffer (main and side-chain).
    template <typename Buffer>
    static void sanitize (Buffer& buffer) noexcept
    {
        const int n = buffer.getNumSamples();
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        {
            auto* d = buffer.getWritePointer (ch);
            for (int i = 0; i < n; ++i)
                if (! std::isfinite (d[i]))
                    d[i] = 0.0f;
        }
    }

    // Call first thing in processBlock: sanitises the input and remembers it for the delayed dry path.
    template <typename Buffer>
    void begin (Buffer& buffer, int numInputChannels) noexcept
    {
        sanitize (buffer);
        const int n = buffer.getNumSamples();

        if (size == 0)
            return;
        // Keep the history even while active, so a switch to bypass starts with the right audio.
        const int chans = juce::jmin (ring.getNumChannels(), numInputChannels);
        int pos = writePos;
        int done = 0;
        while (done < n)
        {
            const int chunk = juce::jmin (n - done, size - pos);
            for (int ch = 0; ch < ring.getNumChannels(); ++ch)
            {
                if (ch < chans)
                    ring.copyFrom (ch, pos, buffer, ch, done, chunk);
                else if (chans > 0)
                    ring.copyFrom (ch, pos, buffer, chans - 1, done, chunk);   // mono in, stereo out
                else
                    ring.clear (ch, pos, chunk);
            }
            done += chunk;
            pos = (pos + chunk) & mask;
        }
        blockStart = writePos;
        writePos = pos;
    }

    // Call last thing in processBlock. `bypassed` = the host asked for bypass this block.
    template <typename Buffer>
    void end (Buffer& out, int latencySamples, bool bypassed) noexcept
    {
        target = bypassed ? 1.0f : 0.0f;
        if (size == 0 || (mix == 0.0f && target == 0.0f))
            return;

        const int n = out.getNumSamples();
        const int lat = juce::jlimit (0, maxLatency, latencySamples);
        const float step = 1.0f / (float) fadeLength;
        float m = mix;
        for (int i = 0; i < n; ++i)
        {
            if (m < target) m = juce::jmin (target, m + step);
            else if (m > target) m = juce::jmax (target, m - step);
            const int readPos = (blockStart + i - lat) & mask;
            for (int ch = 0; ch < out.getNumChannels(); ++ch)
            {
                const float dry = ring.getSample (juce::jmin (ch, ring.getNumChannels() - 1), readPos);
                auto* d = out.getWritePointer (ch);
                d[i] = d[i] * (1.0f - m) + dry * m;
            }
        }
        mix = m;
    }

    bool isActive() const noexcept { return mix > 0.0f || target > 0.0f; }

private:
    juce::AudioBuffer<float> ring;
    int size = 0, mask = 0, writePos = 0, blockStart = 0, fadeLength = 1, maxLatency = 0;
    float mix = 0.0f, target = 0.0f;
};
} // namespace rba
