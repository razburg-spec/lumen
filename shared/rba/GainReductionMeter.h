#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>

// Gain-reduction meter that the host draws in its own mixer, like the dynamics plug-ins that come
// with the DAW. In Pro Tools (AAX) this is the orange gain-reduction bar next to the channel meter;
// JUCE's AAX wrapper turns a parameter in the compressorLimiterGainReductionMeter category into an
// AAX meter tap (AAX_eMeterType_CLGain) and reads getValue() after every processing block.
// AU and VST3 expose it as a read-only meter parameter.
//
// Saved sessions are not affected:
//   - it is NOT part of the AudioProcessorValueTreeState, so it never goes into the saved state;
//   - it is not automatable, and it is added after every existing parameter, so automation and
//     parameter IDs of earlier versions stay exactly as they were;
//   - it is not a RangedAudioParameter, so presets, Reset, StateIO and the state test skip it.
//
// Usage: in the processor's constructor (after the APVTS exists) call
//     addParameter (grMeter = new rba::GainReductionMeter());
// and at the end of processBlock call grMeter->setGainReductionDb (largest GR of the block).
// Never call setValueNotifyingHost on it from the audio thread.
namespace rba
{
class GainReductionMeter : public juce::HostedAudioProcessorParameter
{
public:
    static constexpr auto paramID = "grMeter";

    // Gain reduction as a positive number of dB (0 = none).
    void setGainReductionDb (float db) noexcept
    {
        db = juce::jlimit (0.0f, 60.0f, db);
        // AAX meter taps are linear amplitudes 0..1. Gain-reduction meters read 0 as "no reduction",
        // so report how much of the signal was taken away: 1 - linear gain.
        value.store (1.0f - juce::Decibels::decibelsToGain (-db), std::memory_order_relaxed);
        reductionDb.store (db, std::memory_order_relaxed);
    }

    float getGainReductionDb() const noexcept { return reductionDb.load (std::memory_order_relaxed); }

    float getValue() const override                { return value.load (std::memory_order_relaxed); }
    void setValue (float) override                 {}   // the host cannot drive a meter
    float getDefaultValue() const override         { return 0.0f; }
    juce::String getName (int maximumLength) const override { return juce::String ("Gain Reduction").substring (0, maximumLength); }
    juce::String getLabel() const override         { return "dB"; }
    juce::String getText (float, int) const override { const auto db = getGainReductionDb(); return db > 0.05f ? juce::String (-db, 1) : juce::String ("0.0"); }
    float getValueForText (const juce::String&) const override { return 0.0f; }
    juce::String getParameterID() const override   { return paramID; }
    bool isAutomatable() const override            { return false; }
    bool isMetaParameter() const override          { return false; }
    Category getCategory() const override          { return compressorLimiterGainReductionMeter; }

private:
    std::atomic<float> value { 0.0f }, reductionDb { 0.0f };
};

// True for host meters (input/output/gain-reduction meter categories), which are read-only outputs
// of the plug-in and must be left out of undo history, presets and similar parameter sweeps.
inline bool isMeterParameter (const juce::AudioProcessorParameter& p)
{
    return ((p.getCategory() & 0xffff0000) >> 16) == 2;
}
} // namespace rba
