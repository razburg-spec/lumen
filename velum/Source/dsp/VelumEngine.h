#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include "Filters.h"

// Velum's de-essing engine.
//
// Every mode runs the same chain: a detector per band measures the band's energy *relative to the
// whole voice* (so the result does not depend on the input level), a sibilance gate only lets it act
// while the voice is unvoiced and bright (S, Sh, Tz, Ch), and a narrow dynamic cut removes only the
// excess. Single has one band, Dual two (Sh + S), Sense up to six bands learned from the singer.
class VelumEngine
{
public:
    static constexpr int maxBands = 6;

    enum class Mode { single, dual, sense };
    enum class Phase { zeroLatency, natural, linear };

    struct Band
    {
        float freq = 7000.0f;      // Hz
        float octaves = 0.8f;      // bandwidth
        float rangeDb = 10.0f;     // deepest cut
        float typicalRel = -8.0f;  // the band's usual share of the voice during sibilants (dB)
    };

    // What Learn found: the singer's sibilant regions.
    struct LearnMap
    {
        int numBands = 0;
        std::array<Band, maxBands> bands {};    // rangeDb holds a 0..1 weight (strongest = 1)
        bool valid() const { return numBands > 0; }
    };

    struct Params
    {
        Mode mode = Mode::sense;
        float amount = 0.0f;              // 0..1
        Band single, sh, s;
        bool wide = false;
        float senseRangeDb = 10.0f;
        float speed = 0.5f, character = 0.5f, follow = 0.5f;
        float lookaheadMs = 3.0f;
        float mix = 1.0f, outputDb = 0.0f;
        bool listen = false, midSide = false;   // listen = Delta: hear only what is removed
        // Per band slot. Solo: hear only that band (with Delta: only what that band removes).
        // Bypass: the band keeps listening but does not cut.
        std::array<bool, maxBands> solo {}, bypass {};
        std::array<float, maxBands> senseShift {};   // semitones: the user moves a learned Sense band
        Phase phase = Phase::natural;
    };

    struct Meters
    {
        std::atomic<float> grDb { 0.0f };                       // deepest band cut now
        std::array<std::atomic<float>, maxBands> bandGrDb {};
        std::array<std::atomic<float>, maxBands> bandFreq {};   // where each band sits now (Follow included)
        std::array<std::atomic<float>, maxBands> bandOct {};
        std::atomic<int> numBands { 0 };
        std::atomic<float> inputPeak { 0.0f };

        // Sibilance events: the deepest cut in each 20 ms slice (newest at eventWrite - 1).
        static constexpr int eventCount = 512;
        std::array<std::atomic<float>, eventCount> events {};
        std::atomic<int> eventWrite { 0 };

        // Analyzer taps (mono), read by the editor.
        static constexpr int scopeSize = 16384;
        std::array<float, scopeSize> pre {}, post {};
        std::atomic<int> scopeWrite { 0 };
    };

    enum LearnState { learnIdle = 0, learnListening, learnFailed, learnDone };

    VelumEngine();
    ~VelumEngine();

    void prepare (double sampleRate, int maxBlock, int numChannels);
    void reset();
    void process (juce::AudioBuffer<float>&, const Params&);
    int latencyFor (const Params&) const;

    // Learn: listens to the next 10-20 s of singing (in the background) and builds the band map.
    void startLearn();
    void cancelLearn();
    std::atomic<int> learnState { learnIdle };
    std::atomic<float> learnProgress { 0.0f };   // 0..1 while listening
    std::atomic<bool> mapValid { false };   // a learned map exists (safe to read on the audio thread)

    // Analyse a whole recording at once (blocking; used by the tests).
    LearnMap analyse (const float* mono, int numSamples, bool& ok);

    LearnMap map() const;
    void setMap (const LearnMap&);
    static LearnMap defaultMap();
    static juce::String bandName (float freq);   // "Sh", "S" or "Air"

    Meters meters;

private:
    struct DetChannel
    {
        velum::Biquad hf;                  // > 3 kHz, for the sibilance gate
        velum::Envelope fullEnv, hfEnv;
        std::array<velum::Biquad, maxBands> bp, lo, hi;     // band detector + Follow probes
        std::array<velum::Envelope, maxBands> bandEnv, loEnv, hiEnv;
        std::array<float, maxBands> gr {};           // smoothed cut, dB
        std::array<float, maxBands> shift {};        // Follow offset, octaves
    };
    struct ProcChannel
    {
        velum::Delay delay;   // lookahead (+ the FIR's group delay in Linear)
        std::array<velum::Biquad, maxBands> bp;
        std::array<velum::LinearBand, maxBands> fir;
    };

    void configure (const Params&);
    void updateBandFilters (int band, bool force);
    void pushAnalysis (const float* monoPre, const float* monoPost, int n);

    double sr = 48000.0;
    int blockMax = 512, channels = 2;
    int firTaps = 255, firDelay = 127, maxLookahead = 0;

    std::array<DetChannel, 2> det;
    std::array<ProcChannel, 2> proc;
    std::array<Band, maxBands> bands {};
    std::array<float, maxBands> designedFreq {}, designedOct {};
    int numBands = 1;
    Phase currentPhase = Phase::natural;
    bool currentMidSide = false;
    float smoothMix = 1.0f, smoothOut = 1.0f;
    int eventSamples = 0, eventLen = 960;
    float eventMax = 0.0f;
    int followCounter = 0;
    juce::AudioBuffer<float> dry, detIn;

    // Learn map, shared with the analysis thread and the message thread (the audio thread only try-locks).
    LearnMap sharedMap;
    juce::SpinLock mapLock;
    std::atomic<int> mapVersion { 0 };
    int seenMapVersion = -1;
    LearnMap activeMap;

    class Learner;
    std::unique_ptr<Learner> learner;
};
