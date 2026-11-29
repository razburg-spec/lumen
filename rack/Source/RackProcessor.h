#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <rba/GainReductionMeter.h>
#include "Units.h"

// The Pro Partner Rack: the pack's plug-ins in one chain, in the order the user picks, each with
// its own bypass. The units are the plug-ins' own processors compiled in, so they sound exactly
// like the standalone plug-ins. Latency is the sum of the units' (bypassed units stay delayed by
// their latency, so the total never jumps).
class RackProcessor : public juce::AudioProcessor,
                      private juce::AsyncUpdater
{
public:
    RackProcessor();
    ~RackProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    using AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    int getNumUnits() const { return (int) units.size(); }
    RackUnit& getUnit (int index) { return *units[(size_t) index]; }

    // Processing order (unit indices) and per-unit bypass. Call from the message thread.
    std::vector<int> getOrder() const;
    void moveUnit (int unitIndex, int delta);
    bool isBypassed (int unitIndex) const { return bypassed[(size_t) unitIndex].load(); }
    void setBypassed (int unitIndex, bool b) { bypassed[(size_t) unitIndex] = b; }
    int expandedUnit = 0;   // which unit shows its full interface (GUI state, saved)

    juce::ChangeBroadcaster layoutChanged;

private:
    void handleAsyncUpdate() override { setLatencySamples (wantedLatency.load()); }
    void prepareUnits();

    std::vector<std::unique_ptr<RackUnit>> units;
    std::array<std::atomic<int>, 8> order {};
    std::array<std::atomic<bool>, 8> bypassed {};
    std::vector<juce::AudioBuffer<float>> bypassDelay;
    std::vector<int> bypassPos;
    rba::GainReductionMeter* hostGrMeter = nullptr;
    std::atomic<int> wantedLatency { 0 };
    double rate = 48000.0;
    int blockSize = 512;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RackProcessor)
};
