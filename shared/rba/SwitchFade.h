#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <cmath>

// Click-free switching of settings that rebuild a plug-in's DSP (oversampling, lookahead, phase
// mode, M/S, Delta...). Such a change empties delay lines and filters, so applying it in the middle of
// the music gives a click and a hole. SwitchFade:
//   1. waits until the wanted setting has stayed the same for a moment (a knob being dragged or
//      automated through many values causes one switch, not dozens),
//   2. fades the output out over 5 ms with the old setting still running,
//   3. switches, keeps the output muted while the rebuilt DSP refills (its latency),
//   4. fades back in over 5 ms.
//
//   prepare():      fade.prepare (sampleRate);
//   processBlock(): const auto key = fade.choose (wantedKey, numSamples);   // run the DSP with `key`
//                   ... process ...
//                   fade.apply (buffer, [&] (const Key& k) { return latencyOf (k); });
namespace rba
{
template <typename Key>
class SwitchFade
{
public:
    void prepare (double sampleRate, double settleSeconds = 0.12)
    {
        fadeLength = juce::jmax (1, (int) std::lround (sampleRate * 0.005));
        settle = juce::jmax (0, (int) std::lround (sampleRate * settleSeconds));
        initialised = false;
        phase = Phase::steady;
        gain = 1.0f;
    }

    // The setting the DSP should run with for this block.
    const Key& choose (const Key& wanted, int numSamples)
    {
        if (! initialised)
        {
            applied = candidate = wanted;
            initialised = true;
        }
        if (phase == Phase::steady && ! (wanted == applied))
        {
            if (! (wanted == candidate))
            {
                candidate = wanted;
                stable = 0;
            }
            else
                stable += numSamples;
            if (stable >= settle)
                phase = Phase::fadingOut;
        }
        else if (phase == Phase::steady)
            candidate = applied;
        return applied;
    }

    // Applies the fade to the block just processed. holdFor (key) = samples to stay muted after the switch.
    template <typename Buffer, typename HoldFn>
    void apply (Buffer& buffer, HoldFn&& holdFor)
    {
        if (phase == Phase::steady)
            return;
        const int n = buffer.getNumSamples();
        const float step = 1.0f / (float) fadeLength;
        for (int i = 0; i < n; ++i)
        {
            switch (phase)
            {
                case Phase::fadingOut:
                    gain = juce::jmax (0.0f, gain - step);
                    if (gain <= 0.0f)
                    {
                        applied = candidate;          // takes effect from the next block
                        stable = 0;
                        holdLeft = juce::jmax (0, (int) holdFor (applied)) + fadeLength;
                        phase = Phase::switching;
                    }
                    break;
                case Phase::switching:
                    gain = 0.0f;                      // rest of this block still runs the old setting
                    break;
                case Phase::holding:
                    gain = 0.0f;
                    if (--holdLeft <= 0)
                        phase = Phase::fadingIn;
                    break;
                case Phase::fadingIn:
                    gain = juce::jmin (1.0f, gain + step);
                    if (gain >= 1.0f)
                        phase = Phase::steady;
                    break;
                case Phase::steady:
                    break;
            }
            for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
                buffer.getWritePointer (ch)[i] *= gain;
        }
        if (phase == Phase::switching)
            phase = Phase::holding;
    }

    bool isSwitching() const noexcept { return phase != Phase::steady; }

private:
    enum class Phase { steady, fadingOut, switching, holding, fadingIn };
    Key applied {}, candidate {};
    Phase phase = Phase::steady;
    float gain = 1.0f;
    int fadeLength = 1, settle = 0, stable = 0, holdLeft = 0;
    bool initialised = false;
};
} // namespace rba
