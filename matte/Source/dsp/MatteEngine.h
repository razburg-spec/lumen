#pragma once
#include <juce_dsp/juce_dsp.h>
#include <resonance/ResonanceAnalyzer.h>
#include "../../../eq/Source/dsp/LinearConvolver.h"
#include <array>
#include <atomic>

// Matte's audio engine.
//
// Every hop (512 samples at 48 kHz) the shared resonance analyser turns the detection signal's
// spectrum into a per-bin reduction curve. The curve is applied three ways:
//   Natural: a minimum-phase FIR made from the curve (cepstral method), partitioned convolution.
//   Linear:  the same curve as a linear-phase FIR (latency reported to the host).
//   Live:    zero latency, a bank of dynamic bell filters placed on the curve's deepest cuts.
class MatteEngine
{
public:
    enum class Phase { live = 0, natural = 1, linear = 2 };
    enum class Stereo { link = 0, midSide = 1, split = 2 };

    struct Params
    {
        rba::resonance::Settings analysis;
        Phase phase = Phase::natural;
        Stereo stereo = Stereo::link;
        bool external = false;     // detect on the sidechain input
        bool delta = false;        // listen to what is removed
        float mix = 1.0f;          // 0..1
        float outputDb = 0.0f;
        bool autoGain = true;
    };

    // Shared with the editor through readDisplay(): a log-frequency view, 20 Hz to 20 kHz.
    static constexpr int displayPoints = 768;
    struct Display
    {
        std::array<float, displayPoints> inDb {}, outDb {}, cutDb {};
        float makeupDb = 0.0f;
        float maxCutDb = 0.0f;
        juce::uint32 serial = 0;
    };
    static float displayHz (int i)
    {
        return 20.0f * std::pow (1000.0f, (float) i / (float) (displayPoints - 1));
    }

    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();
    int latencyFor (const Params&) const;

    // Audio thread. sidechain may be null.
    void process (juce::AudioBuffer<float>& main, const juce::AudioBuffer<float>* sidechain, const Params&);

    // ---- Learn (message thread) ----
    void startLearn (float seconds);   // 0 = until stopLearn()
    void stopLearn();
    bool isLearning() const { const int s = learnState.load(); return s == learnRequested || s == learnRunning; }
    float learnProgress() const { return learnProgressValue.load(); }   // 0..1 (open-ended: seconds learned / 60)
    float learnedSeconds() const { return learnedSecondsValue.load(); }
    // Call from the message thread (timer): when a Learn has just finished, builds the new map and
    // returns true.
    bool finishPendingLearn (const rba::resonance::Settings&);

    rba::resonance::LearnMap map;

    bool readDisplay (Display& out) const;   // message thread
    float currentCutDb() const { return maxCut.load(); }

private:
    static constexpr int maxBells = 12;

    struct Bell
    {
        float fc = 1000.0f, db = 0.0f, q = 2.0f;           // smoothed
        float tFc = 1000.0f, tDb = 0.0f, tQ = 2.0f;        // targets
        bool active = false;
        float a1 = 1.0f, a2 = 0.0f, a3 = 0.0f, k = 0.0f, amp = 0.0f;
        std::array<float, 2> ic1 {}, ic2 {};
    };

    struct DetectChannel
    {
        rba::resonance::Analyzer analyzer;
        std::vector<float> power, gainDb, lastBuiltDb;
        std::array<Bell, maxBells> bells;
        LinearConvolver natural, linear;
        bool needsBuild = true;
    };

    void runHop (const Params&, int numDetect);
    void analyse (int ringIndex, std::vector<float>& power, float& levelDb);
    void buildMinimumPhase (const std::vector<float>& gainDb, std::vector<float>& ir);
    void buildLinearPhase (const std::vector<float>& gainDb, std::vector<float>& ir);
    void updateBells (DetectChannel&, const Params&);
    void processBells (DetectChannel&, float* const* data, int numData, int numSamples);
    void publishDisplay (int numDetect);

    double sr = 48000.0;
    int numChans = 2, ratio = 1;
    int fftSize = 2048, hop = 512, bins = 1025, irNatural = 1024, irLinear = 2048;

    // analysis input ring (per detection signal, up to 2), and per-channel copies for link mode
    std::array<std::vector<float>, 2> ring;   // the two detection signals (L/R, or M/S)
    int ringPos = 0, hopCounter = 0;

    std::unique_ptr<juce::dsp::FFT> anaFft, irFft;
    std::vector<float> window, fftWork, powerTmp;
    std::vector<std::complex<float>> cplxA, cplxB;
    std::vector<float> irWork;

    std::array<DetectChannel, 2> det;

    juce::AudioBuffer<float> dryDelay, scratch;
    int dryPos = 0, dryLength = 0;

    Phase activePhase = Phase::natural;
    Stereo activeStereo = Stereo::link;

    float makeupTargetDb = 0.0f, makeupDb = 0.0f, makeupGain = 1.0f, outGain = 1.0f;
    juce::SmoothedValue<float> makeupSmooth, outputSmooth, mixSmooth;

    // learn state machine
    enum { learnIdle = 0, learnRequested = 1, learnRunning = 2, learnFinishing = 3 };
    std::atomic<int> learnState { learnIdle };
    std::atomic<bool> learnStopRequested { false };
    std::atomic<float> learnSecondsWanted { 0.0f }, learnProgressValue { 0.0f }, learnedSecondsValue { 0.0f };
    bool learnDual = false;

    // display
    mutable juce::SpinLock displayLock;
    Display display;
    std::vector<float> spectrumSmoothDb;
    std::array<int, displayPoints> dispLo {}; std::array<float, displayPoints> dispFrac {};
    std::atomic<float> maxCut { 0.0f };
};
