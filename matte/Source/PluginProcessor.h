#pragma once
#include <rba/GainReductionMeter.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "Parameters.h"
#include "dsp/MatteEngine.h"
#include "ParamHistory.h"
#include <rba/StateIO.h>
#include <rba/Activation.h>
#include <rba/Guard.h>
#include <rba/HostBypass.h>

class MatteProcessor : public juce::AudioProcessor,
                       private juce::AsyncUpdater,
                       private juce::Timer
{
public:
    MatteProcessor();
    ~MatteProcessor() override { cancelPendingUpdate(); stopTimer(); }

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

    juce::SharedResourcePointer<rba::Activation> licence;

    MatteEngine::Params currentParams() const;
    MatteEngine& getEngine() { return engine; }

    // ---- Learn and the resonance map (message thread) ----
    void startLearn();
    void stopLearn() { engine.stopLearn(); }
    std::vector<rba::resonance::Node> getNodes() const { return engine.map.getNodes(); }
    void setNodes (const std::vector<rba::resonance::Node>&);    // user edits; saved with the session
    void clearNodes() { setNodes ({}); }
    std::function<void()> onMapChanged;   // editor hook (message thread)
    void pollLearn();                     // message thread: picks up a finished Learn (also run by a timer)

    juce::AudioProcessorValueTreeState apvts { *this, nullptr, "MatteState", createParameterLayout() };
    ParamHistory history { *this };

    static const juce::Identifier mapTag, nodeTag;

private:
    void handleAsyncUpdate() override;
    void timerCallback() override;
    void applyEvaluationGaps (juce::AudioBuffer<float>&, int numSamples);
    void writeMapToState();
    void readMapFromState();

    MatteEngine engine;
    rba::GainReductionMeter* hostGrMeter = nullptr;
    std::atomic<int> wantedLatency { 0 };
    rba::HostBypass hostBypass;
    bool hostBypassed = false;

    // Until Matte is activated on this computer, the track passes unprocessed for 1.5 s every 40 s.
    const juce::uint32 expectedGrant = rba::Activation::grantFor (rba::Activation::thisMachine());
    juce::SharedResourcePointer<rba::Guard> guard;
    rba::GuardVoice guardVoice;
    juce::AudioBuffer<float> dryBuffer;
    juce::int64 evaluationClock = 0;
    int gapPeriod = 0, gapLength = 0;

    std::atomic<float> *depth = nullptr, *focus = nullptr, *speed = nullptr, *rangeLow = nullptr, *rangeHigh = nullptr,
                       *balance = nullptr, *toneProtect = nullptr, *transientProtect = nullptr, *brightnessKeep = nullptr,
                       *phase = nullptr, *stereo = nullptr, *sidechain = nullptr, *delta = nullptr, *mix = nullptr,
                       *output = nullptr, *autoGain = nullptr, *learnLength = nullptr;

    JUCE_DECLARE_WEAK_REFERENCEABLE (MatteProcessor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MatteProcessor)
};
