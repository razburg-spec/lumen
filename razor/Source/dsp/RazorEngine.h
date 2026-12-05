#pragma once
#include <juce_dsp/juce_dsp.h>
#include "Envelope.h"
#include <rba/Immersive.h>

// The whole Razor signal path. Self-contained (no plug-in or parameter classes), so the plug-in,
// the offline render test and the Pro Partner Rack all run the same code.
//
//  in ─ Drive ─ ↑N ─ [M/S] ─ [2 bands: LR4 split, each band clipped at its own ceiling] ─ clipper (ADAA) ─ [M/S] ─ Mix ─ ↓N ─ Lock ─ Level Match ─ out
//          │                                                                      ▲
//          └─ transient detector: lowers the clipper's ceiling for transients and for the body separately
//
// Clipper: one continuous curve family from a hard clip (Shape 0) through ever wider soft knees to a
// fully rounded tanh-like saturation (Shape 100), bounded by the ceiling at every setting. Warmth makes
// the curve asymmetric (a lower, softer negative side: even harmonics), with the DC removed again.
// Above 1x the final clipper also runs first-order anti-derivative anti-aliasing (ADAA), so the
// harmonics that fold back are much lower than oversampling alone would leave.
//
// Transient / Body: a fast and a slow envelope tell the attack of each hit from what follows it. The
// clipper's ceiling then sits Transient dB lower during attacks and Body dB lower in between, so you can
// shave only the snare's peak and leave the bass clean, or thicken the body and keep the hits sharp. The
// output never exceeds the ceiling either way.
//
// M/S: the mid is clipped against what the side leaves free (ceiling minus |side|), so the centre takes
// the clipping and the sides stay clean, while left and right still stay under the ceiling.
//
// Lock: the downsampling filters (and Mix) bring back a little above the ceiling. A 0.5 ms look-ahead
// gain envelope takes it down smoothly instead of clipping again at the host rate (which would bring the
// aliasing straight back).
//
// Immersive (5.0 .. 9.1.6): every channel is clipped on its own (clipping never moves the image), the
// transient detector and Lock work per zone (Front, Surround, Top, LFE) pulled together by Zone Link.
// The LFE passes untouched (only delayed) unless Process LFE is on. M/S is stereo only. Mono and stereo
// run exactly the same arithmetic as before.
//
// The latency is the same at every oversampling factor (each is padded to the slowest), so switching
// between real time and an offline render never shifts the audio.
class RazorEngine
{
public:
    enum class Stereo { leftRight = 0, midSide };
    static constexpr int maxStages = 5;   // 2^5 = 32x (offline)
    static constexpr int maxCh = rba::immersive::maxChannels;
    static constexpr int numZones = rba::immersive::numZones;

    struct Params
    {
        float driveDb = 0.0f;
        float ceilingDb = 0.0f;
        float shape = 0.2f;           // 0 = hard .. 1 = fully rounded
        float warmth = 0.0f;          // 0..1 asymmetry
        bool split = false;           // Transient / Body
        float transientDb = 0.0f;     // 0..12: ceiling lowered during attacks
        float bodyDb = 0.0f;          // 0..12: ceiling lowered between attacks
        float speedMs = 15.0f;        // how long an attack lasts for the detector
        bool bands = false;
        float crossoverHz = 120.0f;
        float lowDb = 0.0f;           // -12..+12: low band's own ceiling relative to the ceiling
        float highDb = 0.0f;
        Stereo stereo = Stereo::leftRight;
        float mix = 1.0f;
        int oversamplingStages = 2;   // real time: 0..4 (1x..16x)
        int renderStages = -1;        // offline: -1 = same as real time, else 0..5
        bool offline = false;
        bool lock = true;             // final sample-peak guard at the ceiling
        bool delta = false;           // listen to what the clipper takes away
        bool levelMatch = false;      // take the Drive back out for listening
        float zoneLink = 1.0f;        // Immersive: 1 = one detector / Lock for all zones, 0 = per zone
        bool processLfe = false;      // Immersive: false = LFE passes untouched
    };

    struct Meters
    {
        std::atomic<float> inputPeak { 0.0f }, outputPeak { 0.0f };   // linear, max since last read
        std::atomic<float> clipDb { 0.0f };                           // current clip depth (dB, positive)
        std::atomic<float> transientShare { 0.0f };                   // 0..1: how much of the clipping hit attacks
        std::atomic<float> audibilityDb { -120.0f };                  // removed energy relative to the signal (dB)
        std::atomic<float> clippedPercent { 0.0f };                   // share of samples being clipped (last ~300 ms)
        std::atomic<int> oversamplingInUse { 4 };
        std::array<std::atomic<float>, numZones> zoneClipDb {};      // Immersive: clip depth per zone (dB), max since last read
        std::array<std::atomic<float>, maxCh> channelPeak {};        // output peak per channel, max since last read

        // Rolling history for the Clip Map: one column every 10 ms.
        static constexpr int historySize = 1024;
        std::array<std::atomic<float>, historySize> histIn {}, histOut {}, histClip {}, histTrans {};
        std::atomic<int> historyWrite { 0 };
    };

    // Speaker layout (call before prepare; mono/stereo need nothing).
    void setLayout (const rba::immersive::Layout& l) { layout = l; }

    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();
    void process (juce::AudioBuffer<float>& main, const Params&);

    // Latency (samples at the host rate). Fixed once prepared.
    int latencyFor (const Params&) const { return totalLatency; }
    static int effectiveStages (const Params& p) { return p.offline && p.renderStages >= 0 ? p.renderStages : p.oversamplingStages; }

    // The static curve for a ceiling of 1.0 (the transfer graph and the tests).
    static float curve (float x, float shape, float warmth);
    // Knee start (fraction of the ceiling) for a Shape setting.
    static float kneeStart (float shape) { return 1.0f - 0.9f * juce::jlimit (0.0f, 1.0f, shape); }

    Meters meters;

private:
    // One side of the curve family (ceiling 1, knee from t to 1). D is the antiderivative of g(u) - u.
    struct Side { double t = 1.0, k = 0.0; bool hard = true; };
    static Side side (double t) { Side s; s.t = juce::jlimit (0.05, 1.0, t); s.k = 1.0 - s.t; s.hard = s.k < 1.0e-6; return s; }
    static double g (double u, const Side& s);
    static double D (double u, const Side& s);

    struct Curve
    {
        Side pos, neg;
        double negScale = 1.0;   // negative ceiling relative to the positive one
        void set (float shape, float warmth);
        // Plain clip at ceiling `c`.
        double clip (double x, double c) const;
        // Residual (clip(x) - x) and its antiderivative at ceiling `c`.
        double residual (double x, double c) const;
        double residualIntegral (double x, double c) const;
    };

    struct Adaa   // first-order ADAA of the residual, one sample of delay
    {
        double x1 = 0;   // previous input
        double d1 = 0;   // residual estimate from the previous step
        double process (double x, double c, const Curve&);
        void reset() { x1 = d1 = 0; }
    };

    struct Half   // the matching one-sample delay for the reference (Mix, Delta, meters)
    {
        double x1 = 0;
        double process (double x) { const double y = x1; x1 = x; return y; }
        void reset() { x1 = 0; }
    };

    struct Lr4   // Linkwitz-Riley 4th order split (two cascaded Butterworth TPT SVFs per side)
    {
        double g = 0, k = 1.4142135623730951;
        double s[4][2] {};
        void set (double hz, double rate);
        void process (double x, double& low, double& high);
        void reset() { for (auto& a : s) a[0] = a[1] = 0; }
    };

    struct Delay
    {
        std::vector<float> buf;
        int len = 0, pos = 0;
        void setLength (int n) { len = juce::jmax (0, n); buf.assign ((size_t) len + 1, 0.0f); pos = 0; }
        float process (float x)
        {
            if (len == 0) return x;
            buf[(size_t) pos] = x;
            pos = (pos + 1) % (len + 1);
            return buf[(size_t) pos];
        }
        void reset() { std::fill (buf.begin(), buf.end(), 0.0f); pos = 0; }
    };

    void configure (const Params&);
    void detectTransients (const juce::AudioBuffer<float>&, int nc, int n, const Params&);
    void detectZones (const juce::AudioBuffer<float>&, int nc, int n, const Params&);
    void clipOversampled (juce::dsp::AudioBlock<float>&, const Params&);
    void finish (juce::AudioBuffer<float>&, int nc, int n, const Params&);
    juce::dsp::Oversampling<float>* oversampler (int stages) const;

    bool clipped (int c, const Params& p) const { return zoneOf[(size_t) c] != rba::immersive::lfe || p.processLfe; }
    void passLfe (juce::AudioBuffer<float>&, int n, bool restore);

    double fs = 48000.0;
    int channels = 2, maxBlock = 512;
    rba::immersive::Layout layout;
    std::array<int, maxCh> zoneOf {};
    bool zonesInUse[numZones] {};
    bool multiZone = false, hasLfe = false;
    vtx::Delay lfePass[maxCh];
    juce::AudioBuffer<float> lfeAside;

    std::unique_ptr<juce::dsp::Oversampling<float>> os[maxStages];
    double maxLatency = 0.0;   // host samples, oversampling plus the ADAA sample
    int osLatency = 0, guardLength = 0, totalLatency = 0;
    vtx::LookaheadEnvelope guardEnv;
    vtx::LookaheadEnvelope zoneGuardEnv[numZones];   // Immersive: Lock per zone
    vtx::Delay guardDelay[maxCh];
    int curStages = -1;
    bool configured = false;

    juce::SmoothedValue<float> driveGain, outGain;
    float prevCeiling = 1.0f, prevShape = 0.2f, prevWarmth = 0.0f, prevLow = 1.0f, prevHigh = 1.0f, prevMix = 1.0f;

    // Transient detector (host rate): per-sample ceiling multipliers and attack weights.
    std::vector<float> ceilMul, attackW;
    float envFast = 0, envSlow = 0, weight = 0;
    // Immersive: one detector per zone, blended with the overall one by Zone Link.
    std::vector<float> zoneCeilMul[numZones], zoneAttackW[numZones];
    float zEnvFast[numZones] {}, zEnvSlow[numZones] {}, zWeight[numZones] {};

    Lr4 split[maxCh];
    double splitHz = -1.0;
    Adaa adaa[maxCh];
    Half refHalf[maxCh];
    Delay osPad[maxCh];
    float dcRes[maxCh] {};

    // Meter state (at the oversampled rate)
    int histCounter = 0, histPeriod = 480;
    float colIn = 0, colOut = 0, colTrans = 0, colTransE = 0;
    double resEnergy = 0, refEnergy = 0, clipCount = 0, sampleCount = 0;
    float audSmooth = -120.0f;
};
