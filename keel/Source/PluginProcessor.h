#pragma once
#include <rba/GainReductionMeter.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "Parameters.h"
#include "dsp/KeelEngine.h"
#include "ParamHistory.h"
#include <rba/StateIO.h>
#include <rba/Activation.h>
#include <rba/Guard.h>
#include <rba/HostBypass.h>

class KeelProcessor : public juce::AudioProcessor,
                      private juce::AsyncUpdater,
                      private juce::Timer
{
public:
    KeelProcessor();
    ~KeelProcessor() override { cancelPendingUpdate(); stopTimer(); }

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
    void updateTrackProperties (const TrackProperties&) override;

    // Saved-state format. Bump when a release changes a parameter's ID, range or meaning,
    // and add the matching step to stateMigrations() plus a golden state in test/state-fixtures.
    static constexpr int stateVersion = 1;
    static const std::vector<rba::state::Migration>& stateMigrations();

    juce::SharedResourcePointer<rba::Activation> licence;

    KeelEngine::Params currentParams() const;
    KeelEngine& getEngine() { return engine; }
    int role() const;   // KeelLink::Role
    int pair() const;   // 1..4

    // The sum of the pair as it leaves the two tracks (message thread, from the link).
    struct SumReadout
    {
        bool valid = false;
        float sumPeakDb = -120.0f;     // kick + bass, sample peak
        float kickRmsDb = -120.0f, bassRmsDb = -120.0f;
        float subCorrelation = 0.0f;   // kick against bass below 120 Hz: +1 adds up, -1 cancels
    };
    SumReadout readSum (std::vector<float>* kickOut = nullptr, std::vector<float>* bassOut = nullptr, int spectrumSize = 0);

    // Message thread: take the pair's latest shared settings, or bring this instance's (also on a timer).
    void syncPair();
    void applyPendingTrackName() { handleUpdateNowIfNeeded(); }   // tests: the track-name role right now

    juce::AudioProcessorValueTreeState apvts { *this, nullptr, "KeelState", createParameterLayout() };
    ParamHistory history { *this };

private:
    void handleAsyncUpdate() override;
    void timerCallback() override;
    void publishShared (KeelLink::PairState&, const std::array<float, 10>&);
    void applyEvaluationGaps (juce::AudioBuffer<float>&, int numSamples);

    KeelEngine engine;
    rba::GainReductionMeter* hostGrMeter = nullptr;

    // Pair sync (message thread).
    int syncedPair = -1;
    bool joined = false;
    juce::uint32 seenVersion = 0;
    std::array<float, 10> lastSynced {};

    // Role from the track name ("Kick", "Bass", "808"...) for a fresh instance.
    juce::String trackName;
    bool stateLoaded = false, autoRoleDone = false;

    // Until Keel is activated on this computer, the track passes unprocessed for 1.5 s every 40 s.
    const juce::uint32 expectedGrant = rba::Activation::grantFor (rba::Activation::thisMachine());
    juce::SharedResourcePointer<rba::Guard> guard;
    rba::GuardVoice guardVoice;
    rba::HostBypass hostBypass;
    bool hostBypassed = false;
    juce::AudioBuffer<float> dryBuffer;
    juce::int64 evaluationClock = 0;
    int gapPeriod = 0, gapLength = 0;

    std::atomic<float> *rolePar = nullptr, *pairPar = nullptr, *delta = nullptr, *balance = nullptr, *kickLevel = nullptr,
                       *bassLevel = nullptr, *subOwner = nullptr, *crossover = nullptr, *subDepth = nullptr, *carve = nullptr,
                       *punch = nullptr, *bassInvert = nullptr, *monoBelow = nullptr;

    JUCE_DECLARE_WEAK_REFERENCEABLE (KeelProcessor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KeelProcessor)
};
