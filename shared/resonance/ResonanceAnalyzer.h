#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <vector>

// Shared resonance analysis engine (Matte, and Velum's Sense mode).
//
// Fed one power spectrum per hop, it returns a per-bin reduction curve in dB:
//   1. peak-hold contour (~350 Hz), so a voice's harmonic comb reads as one contour;
//   2. smoothed spectral envelope (Focus sets its width, 1/3 to 1.5 octave);
//   3. "excess" = contour above the envelope, weighted by ear sensitivity and the Range;
//   4. a Fixed layer from the Learn map (persistent resonances, as editable nodes) and a
//      Moving layer from what sticks out beyond them right now;
//   5. soft-knee reduction capped by Depth, Tone Protect (f0 harmonics), Transient Protect
//      (spectral flux), per-bin attack/release (Speed), light frequency smoothing;
//   6. Brightness Keep gives back part of the slow high-frequency loss as a broad shelf.
//
// Real-time safe after prepare(): no allocation, no locks except the LearnMap's SpinLock.
namespace rba::resonance
{

// One persistent resonance found by Learn (or edited by the user).
struct Node
{
    float hz = 1000.0f;       // centre
    float excessDb = 0.0f;    // how far it stood out when learned
    float cutDb = 0.0f;       // reduction the Fixed layer applies (editable)
    float widthOct = 0.25f;   // width at half depth, in octaves
    bool enabled = true;      // false = deleted by the user (kept so Relearn does not bring it back... unless locked off)
    bool locked = false;      // kept as is through a Relearn
};

// The learned map, shared by every analyser of one plugin instance.
class LearnMap
{
public:
    static constexpr int maxNodes = 8;

    void setNodes (const std::vector<Node>& nodes);   // message thread
    std::vector<Node> getNodes() const;               // any thread except audio
    int numActive() const;

    // Audio thread: copy into a fixed array (try-lock; keeps the previous copy if busy).
    void snapshot (std::array<Node, maxNodes>& out, int& count) const;

    juce::uint32 revision() const { return rev.load(); }

private:
    mutable juce::SpinLock lock;
    std::array<Node, maxNodes> nodes {};
    int count = 0;
    std::atomic<juce::uint32> rev { 0 };
};

struct Settings
{
    float depthDb = 6.0f;          // 0..12, scales and caps the reduction
    float focus = 0.5f;            // 0 surgical .. 1 broad
    float speed = 0.5f;            // 0 fast .. 1 smooth
    float lowHz = 500.0f, highHz = 16000.0f;
    float balance = 0.5f;          // 0 all Moving .. 1 all Fixed
    bool toneProtect = true, transientProtect = true, brightnessKeep = true;
};

class Analyzer
{
public:
    // fftSize: analysis FFT length; hop: samples between frames.
    void prepare (double sampleRate, int fftSize, int hop);
    void reset();

    // Audio thread. power: fftSize/2+1 linear power values. levelDb: RMS of the frame (dBFS).
    // Writes the gain curve (dB, <= +a little with Brightness Keep) into gainDb (same size).
    void process (const float* power, float levelDb, const Settings&, const LearnMap&, float* gainDb);

    // Learn: while learning, excess is accumulated over active frames.
    void startLearn();
    void cancelLearn() { learning = false; }
    bool isLearning() const { return learning; }
    int learnedFrames() const { return learnCount; }
    // Turns the accumulated excess into nodes, merged with the locked nodes of `previous`.
    std::vector<Node> finishLearn (const std::vector<Node>& previous, const Settings&);
    // Merge another analyser's accumulation into this one (stereo split / mid-side learn).
    void absorbLearn (const Analyzer& other);

    // For the display (audio thread writes, read via the engine's snapshot).
    const std::vector<float>& reductionDb() const { return applied; }   // >= 0
    const std::vector<float>& spectrumDb() const { return db; }
    int numBins() const { return bins; }
    float binHz() const { return hzPerBin; }

    static float softCut (float excess);   // soft-knee excess -> reduction (dB)

private:
    void logSmooth (const float* in, float* out, float widthOct);
    void buildWeights (const Settings&);
    float estimateF0 (const float* power) const;

    double sr = 48000.0;
    int fft = 2048, hopSize = 512, bins = 1025;
    float hzPerBin = 23.4f, framesPerSecond = 93.75f;

    std::vector<float> db, prevDb, pk, contour, env, excess, weight, target, smooth, applied, fixedExcess, fixedCut;
    std::vector<float> freqs;

    // log-frequency grid for smoothing (1/48 octave)
    std::vector<float> gridIn, gridOut, prefix;
    std::vector<int> binToGridLo;  std::vector<float> binToGridFrac;
    std::vector<int> gridToBinLo;  std::vector<float> gridToBinFrac;
    float gridStartLog2 = 0.0f;
    static constexpr float gridStep = 1.0f / 48.0f;

    Settings weightsFor; bool weightsValid = false;

    // gate
    float runningMaxDb = -120.0f;

    // transient detector
    float fluxMean = 0.0f, fluxVar = 1.0f; int holdFrames = 0;

    // brightness keep
    float slowLoss = 0.0f;

    // learn
    bool learning = false;
    std::vector<double> learnAcc;
    int learnCount = 0;

    std::array<Node, LearnMap::maxNodes> nodeCopy {}; int nodeCount = 0;
    juce::uint32 nodeRev = 0xffffffff;
};

} // namespace rba::resonance
