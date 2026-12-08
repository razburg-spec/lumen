#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>
#include "KeelLink.h"

// One Keel instance's audio processing. The same engine runs on the kick and on the bass; the role
// decides what it does to its own track:
//   both:  level (+ Balance tilt), the sub split at the crossover (the non-owner steps back below it)
//   bass:  Carve (room under each kick, per 1/3-octave band, only where the bass really competes),
//          polarity, mono below a frequency
//   kick:  Punch (a short lift on the kick's attack)
// The engine also reads and writes the link (KeelLink) itself, so tests can run two of them.
class KeelEngine
{
public:
    struct Params
    {
        int role = KeelLink::kick;   // KeelLink::Role
        int pair = 1;                // 1..4
        bool delta = false;
        float balance = 0.0f;        // -100 .. 100
        float kickDb = 0.0f, bassDb = 0.0f;
        int subOwner = 1;            // 0 kick, 1 shared, 2 bass
        float crossoverHz = 90.0f;
        float subDepthDb = 6.0f;
        float carve = 0.4f;          // 0..1
        float punch = 0.5f;          // 0..1
        bool bassInvert = false;
        float monoHz = 20.0f;        // <= 20.5 = off
    };

    static constexpr float maxCarveDb = 12.0f;
    static constexpr float balanceRangeDb = 3.0f;   // each side moves this much at the ends of Balance

    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();

    // The lookahead every instance reports as latency (same formula on every track, so they line up).
    int latencySamples() const { return lookahead; }

    // timelinePos: host timeline position of the block's first sample. playing: the transport runs
    // (the link only works while it does; stopped, Keel still applies levels, sub and mono).
    void process (juce::AudioBuffer<float>&, juce::int64 timelinePos, bool playing, const Params&);

    // Read-outs for the screen (any thread).
    bool isLinked() const { return linked.load(); }
    int numPartners() const { return partners.load(); }
    float bandCutDb (int band) const { return cut[(size_t) band].load(); }
    float currentCutDb() const { return cutNow.load(); }
    float kickBassCorrelation() const { return correlation.load(); }   // -1..1 in the sub, while the kick sounds
    static float bandHz (int band) { return 31.5f * std::pow (2.0f, (float) band / 3.0f); }

    static float ownGainDb (const Params&);
    static float roleGainDb (const Params&, int role);

    KeelLink::Member& link() { return member; }

private:
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        inline float process (float x)
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return (float) y;
        }
        void clear() { z1 = z2 = 0.0; }
        void setLowPass (double fs, double f, double q);
        void setHighPass (double fs, double f, double q);
        void setBandPass (double fs, double f, double q);   // 0 dB at the centre
        void setPeak (double fs, double f, double q, double gainDb);
    };

    // Linkwitz-Riley 4th order split: low + high sum to an allpass (flat).
    struct Split
    {
        Biquad lp1, lp2, hp1, hp2;
        void set (double fs, double f) { lp1.setLowPass (fs, f, 0.7071); lp2 = lp1; hp1.setHighPass (fs, f, 0.7071); hp2 = hp1; lp1.clear(); lp2.clear(); hp1.clear(); hp2.clear(); }
        void retune (double fs, double f);
        inline void process (float x, float& low, float& high) { low = lp2.process (lp1.process (x)); high = hp2.process (hp1.process (x)); }
        void clear() { lp1.clear(); lp2.clear(); hp1.clear(); hp2.clear(); }
    };

    void updateCarveFilters (int numCh);

    double fs = 48000.0;
    int maxBlock = 512, channels = 2;
    int lookahead = 0;           // reported latency L
    int kickLookahead = 0;       // how far ahead of the bass the kick is watched (carve starts this early)
    int punchLookahead = 0;

    // Own delay line (L samples), per channel.
    std::vector<std::vector<float>> delay;
    int delaySize = 0, delayWrite = 0;

    std::vector<float> partnerAhead, partnerNow;   // the kick(s) as the bass sees them (lookahead / aligned)

    std::array<Split, 2> split;     // sub split per channel
    std::array<Split, 2> mono;      // mono-below split per channel
    float splitHz = 0.0f, monoSplitHz = 0.0f;

    juce::SmoothedValue<float> gainSmooth, subGainSmooth, invertSmooth;

    // Carve.
    std::array<Biquad, KeelLink::numBands> kickBand, bassBand;
    std::array<std::array<Biquad, KeelLink::numBands>, 2> carveEq;
    std::array<float, KeelLink::numBands> kickEnv {}, bassEnv {}, reduction {};
    float kickPeak = 0.0f, bassPeak = 0.0f;
    int carveCountdown = 0;
    static constexpr int carveStep = 16;

    // Phase check between the kick and the bass in the sub.
    Split kickSub, bassSub;
    double xy = 0.0, xx = 0.0, yy = 0.0;

    // Punch (kick).
    float fastEnv = 0.0f, slowEnv = 0.0f;

    KeelLink::Member member;
    std::atomic<bool> linked { false };
    std::atomic<int> partners { 0 };
    std::array<std::atomic<float>, KeelLink::numBands> cut {};
    std::atomic<float> cutNow { 0.0f }, correlation { 0.0f };
};
