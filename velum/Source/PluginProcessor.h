#pragma once
#include <rba/GainReductionMeter.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "Parameters.h"
#include "dsp/VelumEngine.h"
#include "ParamHistory.h"
#include <rba/StateIO.h>
#include <rba/Activation.h>
#include <rba/Guard.h>
#include <rba/HostBypass.h>

class VelumProcessor : public juce::AudioProcessor,
                       private juce::AsyncUpdater
{
public:
    VelumProcessor();
    ~VelumProcessor() override { cancelPendingUpdate(); }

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

    // The learned band map travels with the session (a child of the saved state).
    static juce::ValueTree mapToTree (const VelumEngine::LearnMap&);
    static VelumEngine::LearnMap treeToMap (const juce::ValueTree&);

    // Activation through the site account (shared by every Velum instance).
    juce::SharedResourcePointer<rba::Activation> licence;

    VelumEngine::Params currentParams() const;
    VelumEngine& getEngine() { return engine; }
    VelumEngine::Meters& meters() { return engine.meters; }

    juce::AudioProcessorValueTreeState apvts { *this, nullptr, "VelumState", createParameterLayout() };
    ParamHistory history { *this };   // undo / redo of the user's edits

private:
    void handleAsyncUpdate() override;
    void applyEvaluationGaps (juce::AudioBuffer<float>&, int numSamples);

    VelumEngine engine;
    rba::GainReductionMeter* hostGrMeter = nullptr;   // owned by the processor (addParameter)
    std::atomic<int> wantedLatency { 0 };
    rba::HostBypass hostBypass;
    bool hostBypassed = false;
    bool autoLearnTried = false;

    // Until Velum is activated on this computer, the track passes unprocessed for 1.5 s every 40 s.
    const juce::uint32 expectedGrant = rba::Activation::grantFor (rba::Activation::thisMachine());
    juce::SharedResourcePointer<rba::Guard> guard;   // independent tamper checks (shared/rba/Guard.h)
    rba::GuardVoice guardVoice;
    juce::AudioBuffer<float> dryBuffer;
    juce::int64 evaluationClock = 0;
    int gapPeriod = 0, gapLength = 0;

    std::atomic<float> *mode = nullptr, *amount = nullptr, *singleFreq = nullptr, *singleWidth = nullptr, *singleRange = nullptr,
                       *wide = nullptr, *shFreq = nullptr, *shWidth = nullptr, *shRange = nullptr, *sFreq = nullptr, *sWidth = nullptr,
                       *sRange = nullptr, *senseRange = nullptr, *speed = nullptr, *character = nullptr, *follow = nullptr,
                       *lookahead = nullptr, *mix = nullptr, *output = nullptr, *listen = nullptr, *stereo = nullptr, *phase = nullptr;
    std::array<std::atomic<float>*, VelumEngine::maxBands> solo {}, bypass {}, senseShift {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VelumProcessor)
};
