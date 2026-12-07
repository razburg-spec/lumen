#pragma once
#include <rba/GainReductionMeter.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "Parameters.h"
#include "dsp/GravityEngine.h"
#include "ParamHistory.h"
#include <rba/StateIO.h>
#include <rba/Activation.h>
#include <rba/Guard.h>
#include <rba/HostBypass.h>
#include <rba/SwitchFade.h>

class GravityProcessor : public juce::AudioProcessor,
                         private juce::AsyncUpdater
{
public:
    GravityProcessor();
    ~GravityProcessor() override { cancelPendingUpdate(); }

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    using AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    // Host bypass: the DSP keeps running, the output is the input delayed by the latency (rba::HostBypass).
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

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // Saved-state format. Bump when a release changes a parameter's ID, range or meaning,
    // and add the matching step to stateMigrations() plus a golden state in test/state-fixtures.
    static constexpr int stateVersion = 1;
    static const std::vector<rba::state::Migration>& stateMigrations();

    // Activation through the site account (shared by every Gravity instance).
    juce::SharedResourcePointer<rba::Activation> licence;

    GravityEngine::Params currentParams() const;
    GravityEngine::Meters& meters() { return engine.meters; }
    rba::immersive::Layout busLayout() const { return rba::immersive::Layout::fromChannelSet (getChannelLayoutOfBus (false, 0)); }
    double getHostBpm() const { return hostBpm.load(); }
    bool hasExternalKeyBus() const;

    juce::AudioProcessorValueTreeState apvts { *this, nullptr, "GravityState", createParameterLayout() };
    ParamHistory history { *this };   // undo / redo of the user's edits

private:
    void applyEvaluationGaps (juce::AudioBuffer<float>&, int numSamples);

    GravityEngine engine;
    rba::GainReductionMeter* hostGrMeter = nullptr;   // owned by the processor (addParameter)
    std::atomic<double> hostBpm { 120.0 };

    // Until Gravity is activated on this computer, the track passes unprocessed for 1.5 s every 40 s.
    const juce::uint32 expectedGrant = rba::Activation::grantFor (rba::Activation::thisMachine());
    juce::SharedResourcePointer<rba::Guard> guard;   // independent tamper checks (shared/rba/Guard.h)
    rba::GuardVoice guardVoice;
    rba::HostBypass hostBypass;
    struct SwitchKey
    {
        int oversampling = 1, mode = 0;
        bool operator== (const SwitchKey&) const = default;
    };
    rba::SwitchFade<SwitchKey> switchFade;   // click-free Mode / Oversampling changes
    std::atomic<int> wantedLatency { 0 };
    void handleAsyncUpdate() override { setLatencySamples (wantedLatency.load()); }
    bool hostBypassed = false;
    juce::AudioBuffer<float> dryBuffer;
    juce::int64 evaluationClock = 0;
    int gapPeriod = 0, gapLength = 0;

    std::atomic<float> *mode = nullptr, *topology = nullptr, *threshold = nullptr, *ratio = nullptr, *attack = nullptr,
                       *release = nullptr, *releaseMode = nullptr, *syncNote = nullptr, *detector = nullptr, *scHpf = nullptr,
                       *extKey = nullptr, *color = nullptr, *oversample = nullptr, *mix = nullptr, *makeup = nullptr, *autoGain = nullptr,
                       *zoneLink = nullptr, *processLfe = nullptr, *linkGroup = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GravityProcessor)
};
