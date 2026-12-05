#pragma once
#include <juce_dsp/juce_dsp.h>
#include "Envelope.h"
#include "Loudness.h"
#include <rba/Immersive.h>

// The whole Vertex signal path. Self-contained (no plug-in or parameter classes), so the plug-in,
// the offline render test and later the Pro Partner Rack all run the same code.
//
//  in ─ Input ─ Stereo (Width, Mono Bass) ─ ↑N ─ Ember stage ─ Bass Protect ─ limiter ─ ↓N ─ True Peak guard ─ Level Match ─ Dither ─ out
//                                              (N = 1..32, linear or minimum phase)  │
//                                                                      Delta: what the limiter took out
//
// Limiter: look-ahead envelope (hold, release, one or two moving averages for a soft curve) on the
// oversampled signal, stereo linked. Bass Protect splits the signal at Bass Freq; when a low-end *hit*
// (a kick) pushes into the ceiling, the low band takes up to 8 dB of that reduction itself and recovers
// within ~60 ms, so the kick no longer ducks the whole mix. Sustained bass is limited with the rest of
// the mix, so the low end is never thinned out. Width widens above 250 Hz only, stops before the sides
// outweigh the centre and keeps the overall level (energy) unchanged. The guard after the
// downsampler measures true peak per ITU-R BS.1770-4 (4x interpolation) and catches whatever the
// reconstruction filters add, so the output never exceeds the ceiling on a BS.1770 meter.
//
// Immersive (5.0 .. 9.1.6): every channel belongs to a zone (Front, Surround, Top, LFE, see
// rba/Immersive.h). The limiter and the true-peak guard work out a reduction per zone and Zone Link
// pulls them together (100% = one gain for all, the image never moves). LFE is passed through
// untouched (only delayed by the latency) unless Process LFE is on; then it is its own zone. Width
// and Mono Bass are stereo-only. Mono and stereo run exactly the same code path as before.
//
// The latency is fixed for a given look-ahead and phase mode: every oversampling factor is padded to
// the slowest one, so switching between real-time and offline rendering never shifts the audio.
class VertexEngine
{
public:
    enum class Mode { glass = 0, ember };
    static constexpr int maxStages = 5;   // 2^5 = 32x
    static constexpr int maxCh = rba::immersive::maxChannels;
    static constexpr int numZones = rba::immersive::numZones;

    struct Params
    {
        Mode mode = Mode::glass;
        float inputDb = 0.0f;
        float ceilingDb = 0.0f;
        bool truePeak = true;
        float releaseMs = 100.0f;
        bool autoRelease = true;
        float lookaheadMs = 1.5f;
        bool softEnvelope = true;
        float bassProtect = 0.0f;     // 0..1
        float bassFreqHz = 120.0f;
        float warmth = 0.4f;          // 0..1, Ember only
        float width = 1.0f;           // 0..2
        float monoBassHz = 0.0f;      // 0 = off
        int oversamplingStages = 2;   // real time: 0..4 (1x..16x)
        int renderStages = -1;        // offline: -1 = same as real time, else 0..5
        bool linearPhase = true;
        bool offline = false;
        bool delta = false;
        bool levelMatch = false;
        int ditherBits = 0;           // 0 = off, else 24 / 20 / 16
        float zoneLink = 1.0f;        // Immersive: 1 = one gain for every zone, 0 = zones independent
        bool processLfe = false;      // Immersive: false = LFE passes untouched
    };

    struct Meters
    {
        std::atomic<float> inputPeak { 0.0f }, outputPeak { 0.0f };   // linear, max since last read
        std::atomic<float> gainReductionDb { 0.0f };                  // current, positive dB (wideband)
        std::atomic<float> bassReductionDb { 0.0f };                  // Bass Protect, low band only
        std::atomic<float> guardReductionDb { 0.0f };                 // true-peak guard after the downsampler
        std::atomic<float> truePeakMaxDb { -100.0f };                 // output, since the last meter reset
        std::atomic<float> correlation { 1.0f };
        std::array<std::atomic<float>, numZones> zoneReductionDb {};  // Immersive: limiter + guard per zone (dB)
        std::array<std::atomic<float>, maxCh> channelPeak {};        // output peak per channel, max since last read
        std::atomic<int> oversamplingInUse { 4 };
        std::atomic<bool> resetRequested { false };

        // Rolling history for the waveform display: one column every 20 ms.
        static constexpr int historySize = 1024;
        std::array<std::atomic<float>, historySize> histIn {}, histOut {}, histGr {};
        std::atomic<int> historyWrite { 0 };
    };

    // Listens to the raw input and proposes a starting point (see suggest()).
    struct Assistant
    {
        enum State { idle = 0, listening, done };
        std::atomic<int> state { idle };
        std::atomic<bool> restart { false };
        std::atomic<float> progress { 0.0f };          // 0..1 while listening
        std::atomic<float> inputLufs { -100.0f }, peakDb { -100.0f }, lowRatio { 0.0f }, lraLu { 0.0f };
        static constexpr double listenSeconds = 12.0;
    };

    struct Suggestion
    {
        float inputDb, ceilingDb, releaseMs, bassProtect, lookaheadMs;
        juce::String summary;
    };
    // Starting point for a loudness target, from what the assistant heard.
    static Suggestion suggest (float targetLufs, float targetCeilingDb, float inputLufs, float peakDb, float lowRatio, float lraLu);

    // Speaker layout (call before prepare; mono/stereo need nothing). A layout whose channel count
    // differs from prepare's is ignored and every channel counts as Front.
    void setLayout (const rba::immersive::Layout& l) { layout = l; }
    const rba::immersive::Layout& getLayout() const { return active; }

    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();
    void process (juce::AudioBuffer<float>& main, const Params&);

    // Latency (samples at the host rate) for these settings. Changes only with look-ahead or phase.
    int latencyFor (const Params&) const;
    static int effectiveStages (const Params& p) { return p.offline && p.renderStages >= 0 ? p.renderStages : p.oversamplingStages; }

    void startAssistant();

    Meters meters;
    Assistant assistant;
    vtx::LoudnessMeter loudness;   // output (read from the GUI)

private:
    struct Svf   // 2nd-order Butterworth low-pass (TPT state variable)
    {
        float g = 0, k = 1.41421356f, ic1 = 0, ic2 = 0;
        void set (float hz, double fs)
        {
            g = (float) std::tan (juce::MathConstants<double>::pi * juce::jlimit (5.0, 0.45 * fs, (double) hz) / fs);
        }
        float lowpass (float x)
        {
            const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
            const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1; ic2 = 2.0f * v2 - ic2;
            return v2;
        }
        float highpass (float x)
        {
            const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
            const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1; ic2 = 2.0f * v2 - ic2;
            return x - k * v1 - v2;
        }
        void reset() { ic1 = ic2 = 0; }
    };

    void configure (const Params&);
    void stereoStage (juce::AudioBuffer<float>&, int n, const Params&);
    void limitOversampled (juce::dsp::AudioBlock<float>& block, const Params&, float& blockGr, float& blockBassGr);
    void guardAndFinish (juce::AudioBuffer<float>&, int n, const Params&, float& blockGr);
    void updateMeters (const juce::AudioBuffer<float>& in, const juce::AudioBuffer<float>& out, int n, float grDb, float bassGrDb);
    void runAssistant (const juce::AudioBuffer<float>& raw, int n);
    juce::dsp::Oversampling<float>* oversampler (bool linear, int stages) const;

    bool limited (int c, const Params& p) const { return zoneOf[c] != rba::immersive::lfe || p.processLfe; }
    void passLfe (juce::AudioBuffer<float>&, int n, const Params&, bool restore);

    double fs = 48000.0;
    int channels = 2, maxBlock = 512;
    rba::immersive::Layout layout, active;
    std::array<int, maxCh> zoneOf {};
    bool zonesInUse[numZones] {};
    bool multiZone = false, hasLfe = false;
    vtx::Delay lfePass[maxCh];          // untouched LFE, delayed by the latency
    int lfePassLatency = -1;
    float zoneLimiterDb[numZones] {};   // this block, before the guard

    std::unique_ptr<juce::dsp::Oversampling<float>> osLinear[maxStages], osMinimum[maxStages];
    int maxLatencyLinear = 0, maxLatencyMinimum = 0;

    // Configuration in use (rebuilt when look-ahead, phase, oversampling or envelope shape change).
    int curStages = -1, curLookahead = -1, curPadOs = -1;
    bool curLinear = true, curSoft = true, configured = false;
    int lookaheadBase = 0, guardLookahead = 0;

    juce::AudioBuffer<float> raw;
    juce::SmoothedValue<float> inputGain, widthGain, outGain;
    float prevWarmth = 0.0f, prevBass = 0.0f, prevCeiling = 1.0f, prevKnee = 0.0f;   // ramped per block
    Svf monoSplit[2], bassSplit[maxCh], widthSplit;
    float widthHz = -1.0f, powMid = 0, powSide = 0, powSideHigh = 0, widthComp = 1.0f;
    float monoHz = -1.0f, bassHz = -1.0f;
    // Bass Protect: low-band hit detector
    float lowFast = 0, lowSlow = 0, lowHit = 0;
    float lowFastDecay = 0.99f, lowSlowAttack = 0.001f, lowSlowRelease = 0.0001f, lowHitUp = 0.01f, lowHitDown = 0.001f;

    vtx::LookaheadEnvelope mainEnv[numZones], bassEnv, guardEnv[numZones];
    vtx::Delay lowDelay[maxCh], fullDelay[maxCh], osPad[maxCh], guardDelay[maxCh];
    vtx::BoxLowpass3 boxSplit[maxCh];      // linear-phase Bass Protect split
    vtx::Delay splitInDelay[maxCh], splitLowDelay[maxCh];
    int splitDelayBase = 0;                // latency the linear-phase split adds (host samples)
    vtx::TruePeakDetector guardTp[maxCh], meterTp[maxCh];
    float dcIn[maxCh] {}, dcOut[maxCh] {};

    // Dither (TPDF with first-order error feedback)
    juce::Random rng { 0x5eed };
    float ditherError[maxCh] {};

    // Meter state
    float corrLR = 0, corrLL = 0, corrRR = 0;
    int histCounter = 0, histPeriod = 960;
    float histIn = 0, histOut = 0, histGr = 0;

    // Assistant
    vtx::LoudnessMeter assistMeter;
    Svf assistLow;
    double assistLowEnergy = 0, assistAllEnergy = 0, assistSeconds = 0;
    float assistPeak = 0;
};
