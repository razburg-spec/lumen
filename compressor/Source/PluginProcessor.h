#pragma once
#include <rba/StateIO.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <rba/HostBypass.h>
#include "Parameters.h"
#include "dsp/ChromaEngine.h"
#include <rba/Activation.h>
#include <rba/Guard.h>
#include "ParamHistory.h"
#include <rba/GainReductionMeter.h>

class ChromaProcessor : public juce::AudioProcessor
{
public:
    ChromaProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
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

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // Saved-state format. Bump when a release changes a parameter's ID, range or meaning,
    // and add the matching step to stateMigrations() plus a golden state in test/state-fixtures.
    static constexpr int stateVersion = 1;
    static const std::vector<rba::state::Migration>& stateMigrations();

    juce::AudioProcessorValueTreeState apvts { *this, nullptr, "ChromaState", createParameterLayout() };
    ParamHistory history { *this };   // undo / redo of the user's edits (lives here so it survives closing the window)

    juce::SharedResourcePointer<rba::Activation> licence;

    ChromaEngine::Meters& meters() { return engine.meters; }
    bool hasSidechainInput() const;

private:
    void applyEvaluationGaps (juce::AudioBuffer<float>& main, int numSamples);

    ChromaEngine engine;
    rba::GainReductionMeter* grMeter = nullptr;   // drives the host's own GR meter (Pro Tools mixer); owned by the processor
    juce::AudioBuffer<float> dryBuffer;

    std::atomic<float>* raw (const char* id) { return apvts.getRawParameterValue (id); }
    std::atomic<float> *character, *input, *output, *attack, *release, *ratio, *saturation,
                       *softClip, *parallel, *keyOn, *keySource, *keyFreq, *keyListen;

    // Evaluation gaps: while unlicensed the effect drops out for a moment every 40 s.
    const juce::uint32 expectedGrant = rba::Activation::grantFor (rba::Activation::thisMachine());
    juce::SharedResourcePointer<rba::Guard> guard;   // independent tamper checks (shared/rba/Guard.h)
    rba::GuardVoice guardVoice;
    juce::int64 evaluationClock = 0;
    int gapPeriod = 0, gapLength = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChromaProcessor)
};
