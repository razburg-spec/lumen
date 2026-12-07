#pragma once
#include <rba/GainReductionMeter.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "Parameters.h"
#include "dsp/RazorEngine.h"
#include "ParamHistory.h"
#include <rba/StateIO.h>
#include <rba/Activation.h>
#include <rba/Guard.h>
#include <rba/HostBypass.h>
#include <rba/SwitchFade.h>

class RazorProcessor : public juce::AudioProcessor,
                        private juce::AsyncUpdater
{
public:
    RazorProcessor();
    ~RazorProcessor() override { cancelPendingUpdate(); }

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

    // Activation through the site account (shared by every Shear instance).
    juce::SharedResourcePointer<rba::Activation> licence;

    RazorEngine::Params currentParams() const;
    RazorEngine& getEngine() { return engine; }
    rba::immersive::Layout busLayout() const { return rba::immersive::Layout::fromChannelSet (getChannelLayoutOfBus (false, 0)); }
    RazorEngine::Meters& meters() { return engine.meters; }

    juce::AudioProcessorValueTreeState apvts { *this, nullptr, "RazorState", createParameterLayout() };
    ParamHistory history { *this };   // undo / redo of the user's edits

private:
    void handleAsyncUpdate() override;
    void applyEvaluationGaps (juce::AudioBuffer<float>&, int numSamples);

    RazorEngine engine;
    rba::GainReductionMeter* hostGrMeter = nullptr;   // owned by the processor (addParameter)
    std::atomic<int> wantedLatency { 0 };

    // Until Shear is activated on this computer, the track passes unprocessed for 1.5 s every 40 s.
    const juce::uint32 expectedGrant = rba::Activation::grantFor (rba::Activation::thisMachine());
    juce::SharedResourcePointer<rba::Guard> guard;   // independent tamper checks (shared/rba/Guard.h)
    rba::GuardVoice guardVoice;
    rba::HostBypass hostBypass;
    struct SwitchKey
    {
        int os = 0, render = 0; bool midSide = false, bands = false, delta = false;
        bool operator== (const SwitchKey&) const = default;
    };
    rba::SwitchFade<SwitchKey> switchFade;   // click-free changes of settings that rebuild the DSP
    bool hostBypassed = false;
    juce::AudioBuffer<float> dryBuffer;
    juce::int64 evaluationClock = 0;
    int gapPeriod = 0, gapLength = 0;

    std::atomic<float> *drive = nullptr, *ceiling = nullptr, *shape = nullptr, *warmth = nullptr, *split = nullptr, *transient = nullptr,
                       *body = nullptr, *speed = nullptr, *bands = nullptr, *crossover = nullptr, *lowBand = nullptr, *highBand = nullptr,
                       *stereo = nullptr, *mix = nullptr, *oversample = nullptr, *renderOs = nullptr, *lock = nullptr, *delta = nullptr,
                       *levelMatch = nullptr, *zoneLink = nullptr, *processLfe = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RazorProcessor)
};
