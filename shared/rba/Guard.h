#pragma once
#include "Activation.h"
#include <atomic>

// Second, independent line of defence behind rba::Activation, shared by every plugin.
//
// A cracked copy is made by editing the plugin binary (flipping the licence check) or by
// forging the activation file. Guard looks for evidence that only a cracked copy can
// produce, and never acts on anything a registered user can run into:
//
//   (a) Activation says "licensed" but the signed licence does not verify (three checks
//       in a row, 20 s apart, so a licence expiring at that moment is not a false alarm).
//   (b) the plugin is not licensed, its build inserts evaluation gaps, yet minutes of audio
//       went by without the processor inserting a single one (its check was patched out).
//   (c) macOS release builds: the bundle's code signature is broken or is not ours.
//
// Then, after a while, the cracked copy quietly misbehaves (short dropouts, a slow level
// drift) instead of showing a message, so crackers cannot tell whether their crack works
// and the release earns a reputation for being broken.
//
// Use (one per processor, the state is shared per process):
//   juce::SharedResourcePointer<rba::Guard> guard;
//   rba::GuardVoice guardVoice;   // per instance, audio thread only
//   processBlock:  guard->noteBlock (...); ... guard->process (buffer, guardVoice);
namespace rba
{
struct GuardVoice
{
    juce::uint32 rng = (juce::uint32) juce::Random::getSystemRandom().nextInt() | 1u;
    int untilDrop = 600000, dropLeft = 0;
    float drift = 0.0f;
};

class Guard : private juce::Timer
{
public:
    Guard();
    ~Guard() override;

    // Audio thread. gapsInserted = this block ran the evaluation-gap path.
    void noteBlock (int numSamples, double sampleRate, bool gapsInserted, bool gapsEnabled) noexcept
    {
        const auto ms = (juce::int64) (numSamples * 1000.0 / juce::jmax (1.0, sampleRate));
        if (gapsInserted)
            gapBlocks.fetch_add (1, std::memory_order_relaxed);
        if (gapsEnabled)
            audioMs.fetch_add (ms, std::memory_order_relaxed);
        if (tampered.load (std::memory_order_relaxed))
            tamperedAudioMs.fetch_add (ms, std::memory_order_relaxed);
    }

    // Audio thread, at the very end of processBlock. Does nothing unless tampering was seen.
    template <typename Buffer>
    void process (Buffer& buffer, GuardVoice& v) noexcept
    {
        if (! tampered.load (std::memory_order_relaxed))
            return;
        const auto elapsed = tamperedAudioMs.load (std::memory_order_relaxed);
        if (elapsed < graceMs)
            return;

        const int n = buffer.getNumSamples();
        for (int i = 0; i < n; ++i)
        {
            // xorshift: cheap, no allocation, different on every run.
            v.rng ^= v.rng << 13; v.rng ^= v.rng >> 17; v.rng ^= v.rng << 5;
            if (v.dropLeft > 0)
                --v.dropLeft;
            else if (--v.untilDrop <= 0)
            {
                v.dropLeft = 1800 + (int) (v.rng % 1500);         // ~40-70 ms at 44.1-48 kHz
                v.untilDrop = 1300000 + (int) (v.rng % 2000000);   // every ~30-75 s
            }
            v.drift += 0.0000004f * (float) ((int) (v.rng & 0xff) - 128);
            v.drift = juce::jlimit (-0.12f, 0.0f, v.drift);        // down to about -1.1 dB
            const float gain = v.dropLeft > 0 ? 0.0f : 1.0f + v.drift;
            for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
                buffer.getWritePointer (ch)[i] *= gain;
        }
    }

    bool isTampered() const noexcept { return tampered.load (std::memory_order_relaxed); }

    // Exposed for tests: should this build accept the given licence state as "licensed"?
    static bool licenceAccepted (const juce::String& licenceText, juce::int64 nowMs);
    static bool signatureLooksOurs();

private:
    void timerCallback() override;
    void flag();

    juce::SharedResourcePointer<Activation> activation;
    const juce::uint32 expectedGrant = Activation::grantFor (Activation::thisMachine());
    std::atomic<bool> tampered { false };
    std::atomic<juce::int64> audioMs { 0 }, tamperedAudioMs { 0 };
    std::atomic<juce::uint32> gapBlocks { 0 };
    int strikes = 0;
    juce::int64 audioMsAtLastGap = 0;
    juce::uint32 lastGapBlocks = 0;
    std::unique_ptr<juce::Thread> signatureCheck;

    static constexpr juce::int64 graceMs = 12 * 60 * 1000;   // 12 minutes of audio before anything audible
    static constexpr juce::int64 noGapLimitMs = 4 * 60 * 1000;

    JUCE_DECLARE_NON_COPYABLE (Guard)
};
} // namespace rba
