#pragma once
#include <juce_dsp/juce_dsp.h>
#include "Modes.h"
#include "GainLink.h"
#include <rba/Immersive.h>

// The whole Gravity signal path. Self-contained (no plug-in or parameter classes), so the
// standalone plug-in, the offline render test and later the Pro Partner Rack all run the same code.
//
//   in ─┬─ compressor (mode, topology) ─┐
//       │      ▲ detector: Peak <-> AVG  ├─ Mix ─ Color (oversampled) ─ Makeup / Auto Gain ─ out
//       │      │ of the input (FF) or output (FB), with SC HPF, or the external key
//       └──────────── dry ──────────────┘
//
// No stage adds latency. Color runs oversampled only while it is in use and is skipped entirely
// at 0%. With the defaults (ratio 1:1, Color 0%, Mix 100%, Makeup 0 dB, Auto Gain off) the output is
// bit-identical to the input.
//
// Immersive (5.0 .. 9.1.6): one detector per speaker zone (front, surrounds, tops; the LFE too when
// Process LFE is on), tied together by Zone Link (100% = one gain for all, as on a stereo bus).
// The LFE otherwise passes bit-exact. A Link group ties several instances together (GainLink.h).
class GravityEngine
{
public:
    static constexpr int maxCh = rba::immersive::maxChannels;
    static constexpr int numZones = rba::immersive::numZones;

    enum class ReleaseMode { manual = 0, automatic, sync };
    enum class Topology { feedForward = 0, feedback };

    struct Params
    {
        int mode = GravityModes::vca;
        Topology topology = Topology::feedForward;
        float thresholdDb = 0.0f;
        float ratio = 1.0f;
        float attackMs = 10.0f;
        float releaseMs = 300.0f;
        ReleaseMode releaseMode = ReleaseMode::manual;
        float syncBeats = 0.5f;     // release length in quarter notes (Sync)
        double bpm = 120.0;         // host tempo
        float detector = 0.3f;      // 0 = Peak, 1 = AVG
        float scHpfHz = 20.0f;      // 20 = off
        bool externalKey = false;
        float color = 0.0f;         // 0..1
        int oversampling = 1;       // 0 = 1x, 1 = 2x, 2 = 4x
        float mix = 1.0f;           // 0 = dry, 1 = compressed
        float makeupDb = 0.0f;
        bool autoGain = false;
        float zoneLink = 1.0f;      // Immersive: 1 = one gain for all zones, 0 = each zone on its own
        bool processLfe = false;    // Immersive: false = LFE passes untouched
        int linkGroup = 0;          // 0 = off, 1..4 = compress together with other instances in that group
    };

    struct Meters
    {
        std::atomic<float> inputPeak { 0.0f }, outputPeak { 0.0f };   // linear, max since last read
        std::atomic<float> gainReductionDb { 0.0f };                  // current, positive dB
        std::atomic<float> glueDb { 0.0f };       // how much the short-term level swings were reduced (dB)
        std::atomic<float> punchLossDb { 0.0f };  // how much the crest factor (peak over average) dropped (dB)
        std::atomic<float> autoGainDb { 0.0f };   // the level match Auto Gain is applying
        std::atomic<float> releaseMsInUse { 300.0f };
        std::atomic<bool> externalKeyMissing { false };
        std::array<std::atomic<float>, numZones> zoneGrDb {};   // Immersive: gain reduction per zone (dB), max since last read
        std::array<std::atomic<float>, maxCh> channelPeak {};    // output peak per channel, max since last read
        std::atomic<float> linkFloorDb { 0.0f };   // reduction coming from the Link group
        std::atomic<int> linkMembers { 0 };        // other instances in the group
    };

    // Speaker layout (call before prepare; mono/stereo need nothing).
    void setLayout (const rba::immersive::Layout& l) { layout = l; }
    const rba::immersive::Layout& getLayout() const { return layout; }

    void prepare (double sampleRate, int maxBlockSize, int numChannels);

    // Latency the engine adds: the Color stage's oversampling filters delay it by a few samples, and
    // the plain path is delayed by the same amount so both line up (reported to the host).
    int latencyFor (const Params& p) const;
    void reset();

    // main: the track (1 to 16 channels, in place). sidechain: the host's key input, or nullptr.
    void process (juce::AudioBuffer<float>& main, const juce::AudioBuffer<float>* sidechain, const Params&);

    // Release time Sync uses, in ms, for a length in quarter notes at a tempo.
    static float syncReleaseMs (float beats, double bpm);

    // Static curve: gain reduction in dB for a detector level (used by the GUI and the tests).
    static float staticGainReduction (float levelDb, float thresholdDb, float ratio, const GravityModes::Voice&);

    Meters meters;

private:
    struct OnePole
    {
        float g = 0.0f, s = 0.0f;
        void setCutoff (float hz, float fs)
        {
            hz = juce::jlimit (5.0f, 0.45f * fs, hz);
            const float wc = std::tan (juce::MathConstants<float>::pi * hz / fs);
            g = wc / (1.0f + wc);
        }
        float lowpass (float x) { const float v = (x - s) * g; const float y = v + s; s = y + v; return y; }
        float highpass (float x) { return x - lowpass (x); }
        void reset() { s = 0.0f; }
    };

    // 2nd-order high-pass (two cascaded one-poles) for the detector's SC HPF.
    struct DetectorHpf
    {
        OnePole a, b;
        void set (float hz, float fs) { a.setCutoff (hz, fs); b.setCutoff (hz, fs); }
        float process (float x) { return b.highpass (a.highpass (x)); }
        void reset() { a.reset(); b.reset(); }
    };

    void processChunk (juce::AudioBuffer<float>& main, const juce::AudioBuffer<float>* key, int start, int n, const Params&);
    void colourBlock (float* const* ch, int numCh, int numSamples, const Params&, float grDb);
    void buildZones();
    void measure (const float* const* in, const float* const* out, int numChannels, int numSamples, bool isInput);

    double fs = 48000.0;
    int channels = 2, maxBlock = 512;

    juce::AudioBuffer<float> dry, colourBuf, lfeAside;

    // Speaker layout and zones
    rba::immersive::Layout layout;
    std::array<int, maxCh> zoneOf {};
    std::array<std::array<int, maxCh>, numZones> zoneCh {};
    std::array<int, numZones> zoneCount {};
    bool multiZone = false;

    // Detector / gain state, one per zone (stereo and mono use zone 0 only)
    struct ZoneState
    {
        float rms = 0.0f;          // mean square for the AVG detector
        float env = 0.0f;          // smoothed gain reduction (dB), manual release
        float fast = 0.0f, slow = 0.0f;
        float lastGainDb = 0.0f;   // for the feedback topology
    };
    std::array<ZoneState, numZones> zs {};
    DetectorHpf hpf[maxCh], modeHpf[maxCh];

    // Cross-instance link
    GainLink::Member link;
    float linkEnv = 0.0f, linkTarget = 0.0f;
    float lastModeHpf = -1.0f;
    float lastHpf = -1.0f;

    // Color stage
    std::unique_ptr<juce::dsp::Oversampling<float>> os2, os4;
    OnePole lowSplit[maxCh], topLp[maxCh];
    juce::SmoothedValue<float> colourAmount, colourPath, mixAmount, outGain;
    float dcIn[maxCh] {}, dcOut[maxCh] {};
    float inherentEnv = 0.0f;   // level the gain element's distortion is scaled to
    int lastOversampling = -1;
    // Delays the uncoloured signal by the oversampler's latency so the two paths stay aligned.
    static constexpr int alignSize = 64;
    float alignRing[maxCh][alignSize] {};
    int alignPos = 0;
    float lfeRing[alignSize] {};   // the untouched LFE, delayed by the same latency as the other speakers
    int lfePos = 0;
    void alignInPlace (float* const* ch, int numCh, int n, int latency);

    // Glue / punch analysis (input and output measured the same way)
    struct Analysis
    {
        float ms = 0.0f;          // ~400 ms mean square
        float peak = 0.0f;        // peak hold with ~300 ms decay
        float meanDb = -60.0f;    // slow average of the short-term level (dB)
        float varDb = 0.0f;       // slow average of its squared deviation
        float crestDb = 0.0f;
    } inA, outA;
    float autoGainDb = 0.0f;
    float autoGainTarget = 0.0f;
    bool firstBlock = true;
};
