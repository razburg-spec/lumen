#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <rba/GainReductionMeter.h>
#include <rba/Immersive.h>
#include "Units.h"

// A unit's own parameter, published to the host under the rack ("gravity_threshold", shown as
// "Gravity Threshold"). Values pass straight through, both ways: host automation moves the unit's
// knob, and touching the knob in the rack records automation. IDs are permanent.
class UnitParameter : public juce::AudioProcessorParameterWithID,
                      private juce::AudioProcessorParameter::Listener
{
public:
    UnitParameter (const juce::String& unitKey, const juce::String& unitName, juce::AudioProcessorParameter& inner, const juce::String& innerId);
    ~UnitParameter() override { detach(); }
    void detach();   // before the unit's processor goes away

    float getValue() const override { return inner != nullptr ? inner->getValue() : 0.0f; }
    void setValue (float) override;
    float getDefaultValue() const override { return inner != nullptr ? inner->getDefaultValue() : 0.0f; }
    juce::String getText (float v, int len) const override { return inner != nullptr ? inner->getText (v, len) : juce::String(); }
    float getValueForText (const juce::String& t) const override { return inner != nullptr ? inner->getValueForText (t) : 0.0f; }
    juce::String getLabel() const override { return inner != nullptr ? inner->getLabel() : juce::String(); }
    int getNumSteps() const override { return inner != nullptr ? inner->getNumSteps() : juce::AudioProcessor::getDefaultNumParameterSteps(); }
    bool isDiscrete() const override { return inner != nullptr && inner->isDiscrete(); }
    bool isBoolean() const override { return inner != nullptr && inner->isBoolean(); }
    juce::StringArray getAllValueStrings() const override { return inner != nullptr ? inner->getAllValueStrings() : juce::StringArray(); }

private:
    void parameterValueChanged (int, float) override;
    void parameterGestureChanged (int, bool starting) override;

    juce::AudioProcessorParameter* inner = nullptr;
    std::atomic<bool> fromHost { false };
};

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
    // Host bypass of the whole rack: every unit runs in its own latency-compensated bypass, so the
    // track stays in time (the rack keeps reporting the same latency) and switching crossfades.
    void processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer& m) override
    {
        hostBypassed = true;
        processBlock (b, m);
        hostBypassed = false;
    }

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
    bool isBypassed (int unitIndex) const { return bypassParams[(size_t) unitIndex]->get(); }
    void setBypassed (int unitIndex, bool b) { *bypassParams[(size_t) unitIndex] = b; }
    int expandedUnit = 0;   // which unit shows its full interface (GUI state, saved)

    juce::ChangeBroadcaster layoutChanged;

private:
    void handleAsyncUpdate() override { setLatencySamples (wantedLatency.load()); }
    void prepareUnits();

    std::vector<std::unique_ptr<RackUnit>> units;
    // Processing order, packed 4 bits per slot into one word so the audio thread always reads a
    // whole, consistent order (a reorder can never make it run one unit twice and skip another).
    std::atomic<juce::uint32> packedOrder { 0 };
    void storeOrder (const std::vector<int>& o)
    {
        juce::uint32 w = 0;
        for (size_t i = 0; i < o.size() && i < 8; ++i)
            w |= (juce::uint32) (o[i] & 0xf) << (4 * i);
        packedOrder.store (w);
    }
    static int slotOf (juce::uint32 w, size_t k) { return (int) ((w >> (4 * k)) & 0xf); }
    std::vector<juce::AudioParameterBool*> bypassParams;   // per unit, automatable
    std::vector<UnitParameter*> unitParams;
    rba::GainReductionMeter* hostGrMeter = nullptr;
    std::atomic<int> wantedLatency { 0 };
    bool hostBypassed = false;
    double rate = 48000.0;
    int blockSize = 512;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RackProcessor)
};
