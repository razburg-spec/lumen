// Offline checks of the Keel engine and the link (no plug-in host needed). Exit code 0 = all passed.
// Two engines in this process stand in for the kick track and the bass track in a host.
#include "../Source/dsp/KeelEngine.h"
#include "../Source/Parameters.h"
#include <cstdio>
#include <random>
#include <functional>

namespace
{
    int failures = 0;
    void check (bool ok, const char* what, double value = 0.0)
    {
        std::printf ("%s  %-72s %10.3f\n", ok ? "PASS" : "FAIL", what, value);
        if (! ok) ++failures;
    }

    constexpr double fs = 48000.0;
    constexpr int block = 512;
    constexpr double hitEvery = 0.5;
    const double twoPi = 2.0 * juce::MathConstants<double>::pi;

    // Kick: pitch drop 110 -> 52 Hz, 300 ms body, a click on top. One every 0.5 s, from 0.25 s.
    juce::AudioBuffer<float> makeKick (double seconds)
    {
        const int n = (int) (seconds * fs);
        juce::AudioBuffer<float> b (2, n);
        b.clear();
        for (double t0 = 0.25; t0 < seconds - 0.4; t0 += hitEvery)
        {
            double ph = 0.0;
            const int s0 = (int) (t0 * fs);
            for (int i = 0; i < (int) (0.4 * fs) && s0 + i < n; ++i)
            {
                const double t = i / fs;
                const double f = 52.0 + 58.0 * std::exp (-t / 0.03);
                ph += f / fs;
                const double body = std::sin (twoPi * ph) * std::exp (-t / 0.12);
                const double click = (i < 96 ? (1.0 - i / 96.0) * std::sin (twoPi * 2500.0 * t) * 0.3 : 0.0);
                const float v = (float) (0.8 * body + click);
                b.addSample (0, s0 + i, v);
                b.addSample (1, s0 + i, v);
            }
        }
        return b;
    }

    // Bass: a held note with harmonics. 55 Hz (fights the kick) for the first half, 220 Hz after.
    // Right channel gets a little extra low content so mono-below has something to fold.
    juce::AudioBuffer<float> makeBass (double seconds)
    {
        const int n = (int) (seconds * fs);
        juce::AudioBuffer<float> b (2, n);
        double ph = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double t = i / fs;
            const double f = t < seconds * 0.5 ? 55.0 : 220.0;
            ph += f / fs; ph -= std::floor (ph);
            const double v = 0.45 * std::sin (twoPi * ph) + 0.15 * std::sin (2.0 * twoPi * ph) + 0.08 * std::sin (3.0 * twoPi * ph);
            b.setSample (0, i, (float) v);
            b.setSample (1, i, (float) (v + 0.1 * std::sin (twoPi * 41.0 * t)));
        }
        return b;
    }

    struct Track
    {
        KeelEngine engine;
        juce::AudioBuffer<float> audio;
        KeelEngine::Params params;
    };

    enum class Order { kickFirst, bassFirst, alternate };

    // Runs both tracks block by block like a host: same timeline, same block sizes.
    void runPair (Track& kick, Track& bass, Order order, std::function<int (int)> blockSize = {},
                  std::function<juce::int64 (juce::int64)> timeline = {}, bool playing = true)
    {
        const int n = kick.audio.getNumSamples();
        int k = 0;
        for (int s = 0; s < n; ++k)
        {
            const int len = juce::jmin (blockSize ? blockSize (k) : block, n - s);
            const juce::int64 pos = timeline ? timeline (s) : s;
            auto step = [&] (Track& t)
            {
                juce::AudioBuffer<float> view (t.audio.getArrayOfWritePointers(), 2, s, len);
                t.engine.process (view, pos, playing, t.params);
            };
            const bool kickFirst = order == Order::kickFirst || (order == Order::alternate && (k % 2) == 0);
            if (kickFirst) { step (kick); step (bass); }
            else           { step (bass); step (kick); }
            s += len;
        }
    }

    // Sum of squares of a band (narrow DFT around f) over [from, to) samples.
    double bandEnergy (const juce::AudioBuffer<float>& b, int ch, double f, int from, int to)
    {
        double re = 0.0, im = 0.0;
        for (int i = juce::jmax (0, from); i < juce::jmin (to, b.getNumSamples()); ++i)
        {
            const double w = 0.5 - 0.5 * std::cos (twoPi * (i - from + 0.5) / (to - from));
            re += b.getSample (ch, i) * w * std::cos (twoPi * f * i / fs);
            im += b.getSample (ch, i) * w * std::sin (twoPi * f * i / fs);
        }
        return re * re + im * im;
    }

    double energy (const juce::AudioBuffer<float>& b, int ch, int from, int to)
    {
        double e = 0.0;
        for (int i = juce::jmax (0, from); i < juce::jmin (to, b.getNumSamples()); ++i)
            e += (double) b.getSample (ch, i) * b.getSample (ch, i);
        return e;
    }

    double db (double ratio) { return 10.0 * std::log10 (ratio + 1.0e-30); }

    std::unique_ptr<Track> track (int role, double seconds, int pair = 1)
    {
        auto t = std::make_unique<Track>();
        t->engine.prepare (fs, block, 2);
        t->audio = role == KeelLink::kick ? makeKick (seconds) : makeBass (seconds);
        t->params.role = role;
        t->params.pair = pair;
        return t;
    }

    // Bass output for a given kick/bass setting (fresh engines each time).
    juce::AudioBuffer<float> bassOut (KeelEngine::Params bp, KeelEngine::Params kp, double seconds, Order order = Order::kickFirst,
                                      std::function<int (int)> blockSize = {}, int kickPair = 1)
    {
        auto k = track (KeelLink::kick, seconds, kickPair);
        auto b = track (KeelLink::bass, seconds);
        kp.role = KeelLink::kick; kp.pair = kickPair;
        bp.role = KeelLink::bass; bp.pair = 1;
        k->params = kp; b->params = bp;
        runPair (*k, *b, order, blockSize);
        return b->audio;
    }
}

int main()
{
    const double seconds = 6.0;
    if (std::getenv ("KEEL_DEBUG") != nullptr)
    {
        auto k = track (KeelLink::kick, 6.0), b = track (KeelLink::bass, 6.0);
        b->params.carve = 1.0f;
        const int n = k->audio.getNumSamples();
        for (int s = 0; s < n; s += 128)
        {
            const int len = juce::jmin (128, n - s);
            juce::AudioBuffer<float> kv (k->audio.getArrayOfWritePointers(), 2, s, len), bv (b->audio.getArrayOfWritePointers(), 2, s, len);
            k->engine.process (kv, s, true, k->params);
            b->engine.process (bv, s, true, b->params);
            const double t = (s - b->engine.latencySamples()) / fs;
            if ((t > 1.24 && t < 1.36) || (t > 4.24 && t < 4.36))
            {
                std::printf ("t=%.3f ", t);
                for (int i = 0; i < KeelLink::numBands; ++i) std::printf ("%5.1f ", b->engine.bandCutDb (i));
                std::printf ("\n");
            }
        }
        return 0;
    }
    KeelEngine probe;
    probe.prepare (fs, block, 2);
    const int L = probe.latencySamples();
    check (L == block + juce::roundToInt (0.003 * fs), "latency = block + 3 ms lookahead (same on both tracks)", L);

    KeelEngine::Params on;  on.carve = 1.0f; on.punch = 0.5f;
    KeelEngine::Params off = on; off.carve = 0.0f;
    KeelEngine::Params kickDefault;

    // 1. The order the host runs the tracks in must not matter.
    {
        const auto a = bassOut (on, kickDefault, seconds, Order::kickFirst);
        const auto b = bassOut (on, kickDefault, seconds, Order::bassFirst);
        const auto c = bassOut (on, kickDefault, seconds, Order::alternate);
        float maxDiff = 0.0f;
        for (int i = 0; i < a.getNumSamples(); ++i)
            maxDiff = juce::jmax (maxDiff, std::abs (a.getSample (0, i) - b.getSample (0, i)), std::abs (a.getSample (0, i) - c.getSample (0, i)));
        check (maxDiff < 1.0e-6f, "bass output identical whether kick or bass is processed first", maxDiff);
    }

    // 2. Same with block sizes that change every block (as some hosts do), up to the declared maximum.
    {
        std::mt19937 rng (3);
        std::vector<int> sizes (4000);
        for (auto& s : sizes) s = 32 + (int) (rng() % (block - 31));
        auto sz = [&] (int k) { return sizes[(size_t) k % sizes.size()]; };
        const auto a = bassOut (on, kickDefault, seconds, Order::kickFirst, sz);
        const auto b = bassOut (on, kickDefault, seconds, Order::bassFirst, sz);
        float maxDiff = 0.0f;
        for (int i = 0; i < a.getNumSamples(); ++i)
            maxDiff = juce::jmax (maxDiff, std::abs (a.getSample (0, i) - b.getSample (0, i)));
        check (maxDiff < 1.0e-6f, "order independent with changing block sizes", maxDiff);
    }

    // 3. Carve: room under each kick, in the clash zone, and not between hits.
    const auto carved = bassOut (on, kickDefault, seconds);
    const auto plain  = bassOut (off, kickDefault, seconds);
    {
        double hitOn = 0, hitOff = 0, gapOn = 0, gapOff = 0, earlyOn = 0, earlyOff = 0;
        for (double t0 = 0.75; t0 < seconds * 0.5 - 0.4; t0 += hitEvery)
        {
            const int s0 = (int) (t0 * fs) + L;   // output is delayed by L
            hitOn  += bandEnergy (carved, 0, 55.0, s0, s0 + (int) (0.06 * fs));
            hitOff += bandEnergy (plain,  0, 55.0, s0, s0 + (int) (0.06 * fs));
            earlyOn  += energy (carved, 0, s0, s0 + (int) (0.004 * fs));
            earlyOff += energy (plain,  0, s0, s0 + (int) (0.004 * fs));
            gapOn  += bandEnergy (carved, 0, 55.0, s0 + (int) (0.41 * fs), s0 + (int) (0.49 * fs));
            gapOff += bandEnergy (plain,  0, 55.0, s0 + (int) (0.41 * fs), s0 + (int) (0.49 * fs));
        }
        check (db (hitOff / hitOn) > 4.0, "bass at 55 Hz steps back under the kick (dB)", db (hitOff / hitOn));
        check (db (gapOff / gapOn) < 1.0, "and comes back once the kick has ended (dB left)", db (gapOff / gapOn));
        check (db (earlyOff / earlyOn) > 1.0, "room is already made in the first 4 ms of each hit (dB)", db (earlyOff / earlyOn));
    }

    // 4. Note-aware: when the bass plays 220 Hz (above the kick) it is moved much less at its note.
    {
        double low = 0, lowRef = 0, high = 0, highRef = 0;
        for (double t0 = 0.75; t0 < seconds * 0.5 - 0.4; t0 += hitEvery)
        {
            const int s0 = (int) (t0 * fs) + L;
            low += bandEnergy (carved, 0, 55.0, s0, s0 + (int) (0.06 * fs));
            lowRef += bandEnergy (plain, 0, 55.0, s0, s0 + (int) (0.06 * fs));
        }
        for (double t0 = seconds * 0.5 + 0.25; t0 < seconds - 0.5; t0 += hitEvery)
        {
            const int s0 = (int) (t0 * fs) + L;
            high += bandEnergy (carved, 0, 220.0, s0, s0 + (int) (0.06 * fs));
            highRef += bandEnergy (plain, 0, 220.0, s0, s0 + (int) (0.06 * fs));
        }
        const double clash = db (lowRef / low), clear = db (highRef / high);
        check (clear < clash - 2.0, "a note clear of the kick is carved less than one on top of it (dB)", clear);
    }

    // 5. No link (different pair) = no carve.
    {
        const auto unlinked = bassOut (on, kickDefault, seconds, Order::kickFirst, {}, 2);
        float maxDiff = 0.0f;
        for (int i = 0; i < plain.getNumSamples(); ++i)
            maxDiff = juce::jmax (maxDiff, std::abs (unlinked.getSample (0, i) - plain.getSample (0, i)));
        check (maxDiff < 1.0e-6f, "a bass in another pair is not carved", maxDiff);
    }

    // 6. The sum peaks lower with carve.
    {
        const auto k = makeKick (seconds);
        float peakOn = 0.0f, peakOff = 0.0f;
        for (int i = L; i < k.getNumSamples(); ++i)
        {
            const float kv = k.getSample (0, i - L);
            peakOn = juce::jmax (peakOn, std::abs (kv + carved.getSample (0, i)));
            peakOff = juce::jmax (peakOff, std::abs (kv + plain.getSample (0, i)));
        }
        check (peakOn < peakOff * 0.95f, "kick + bass sum peaks lower (dB)", 20.0 * std::log10 (peakOn / peakOff));
    }

    // 7. Punch lifts the kick's attack, not its tail.
    {
        auto runKick = [&] (float punch)
        {
            auto k = track (KeelLink::kick, 2.0, 3);   // alone in pair C
            k->params.punch = punch;
            juce::AudioBuffer<float> dummy;
            for (int s = 0; s < k->audio.getNumSamples(); s += block)
            {
                juce::AudioBuffer<float> view (k->audio.getArrayOfWritePointers(), 2, s, juce::jmin (block, k->audio.getNumSamples() - s));
                k->engine.process (view, s, true, k->params);
            }
            return k->audio;
        };
        const auto lifted = runKick (1.0f), flat = runKick (0.0f);
        const int s0 = (int) (0.75 * fs) + L;
        const double attack = db (energy (lifted, 0, s0, s0 + (int) (0.01 * fs)) / energy (flat, 0, s0, s0 + (int) (0.01 * fs)));
        const double tail = db (energy (lifted, 0, s0 + (int) (0.2 * fs), s0 + (int) (0.3 * fs)) / energy (flat, 0, s0 + (int) (0.2 * fs), s0 + (int) (0.3 * fs)));
        check (attack > 1.0, "Punch lifts the kick's first 10 ms (dB)", attack);
        check (std::abs (tail) < 0.5, "and leaves its tail (dB)", tail);
    }

    // 8. Sub Owner: Kick owns the sub -> the bass steps back below the crossover by Sub Depth.
    {
        auto bp = off; bp.subOwner = 0; bp.subDepthDb = 9.0f;
        auto kp = kickDefault; kp.subOwner = 0; kp.subDepthDb = 9.0f;
        const auto stepped = bassOut (bp, kp, 2.0);
        const auto ref = bassOut (off, kickDefault, 2.0);
        const int a = (int) (0.5 * fs), b = (int) (0.9 * fs);
        const double sub = db (bandEnergy (ref, 0, 55.0, a, b) / bandEnergy (stepped, 0, 55.0, a, b));
        const double top = db (bandEnergy (ref, 0, 165.0, a, b) / bandEnergy (stepped, 0, 165.0, a, b));
        check (sub > 6.0 && sub < 10.0, "bass steps back below the crossover by about Sub Depth (dB)", sub);
        check (std::abs (top) < 1.0, "and keeps its upper harmonics (dB)", top);
    }

    // 9. Balance: +100 = bass +3 dB, kick -3 dB.
    {
        KeelEngine::Params p; p.balance = 100.0f;
        p.role = KeelLink::bass;
        check (std::abs (KeelEngine::ownGainDb (p) - 3.0f) < 1.0e-4f, "Balance +100: bass +3 dB", KeelEngine::ownGainDb (p));
        p.role = KeelLink::kick;
        check (std::abs (KeelEngine::ownGainDb (p) + 3.0f) < 1.0e-4f, "Balance +100: kick -3 dB", KeelEngine::ownGainDb (p));
    }

    // 10. Mono below: the bass's left and right match below the frequency.
    {
        auto bp = off; bp.monoHz = 120.0f;
        const auto m = bassOut (bp, kickDefault, 2.0);
        const int a = (int) (0.5 * fs), b = (int) (1.5 * fs);
        const double diff = bandEnergy (m, 0, 41.0, a, b) / juce::jmax (1.0e-12, bandEnergy (m, 1, 41.0, a, b));
        check (std::abs (db (diff)) < 0.5, "Mono Below folds the sub to mono (L/R dB at 41 Hz)", db (diff));
    }

    // 11. Stopped transport: no link, nothing breaks.
    {
        auto k = track (KeelLink::kick, 1.0), b = track (KeelLink::bass, 1.0);
        b->params.carve = 1.0f;
        runPair (*k, *b, Order::kickFirst, {}, {}, false);
        bool finite = true;
        for (int i = 0; i < b->audio.getNumSamples(); ++i) finite = finite && std::isfinite (b->audio.getSample (0, i));
        check (finite && ! b->engine.isLinked(), "stopped transport: unlinked and clean", 0.0);
    }

    // 12. A loop that jumps back on the timeline: still linked and clean.
    {
        auto k = track (KeelLink::kick, 4.0), b = track (KeelLink::bass, 4.0);
        b->params.carve = 1.0f;
        const juce::int64 loop = (juce::int64) (1.0 * fs);
        runPair (*k, *b, Order::bassFirst, {}, [&] (juce::int64 s) { return 100000 + (s % loop); });
        bool finite = true;
        for (int i = 0; i < b->audio.getNumSamples(); ++i) finite = finite && std::isfinite (b->audio.getSample (0, i));
        check (finite && b->engine.isLinked(), "loop playback: still linked and clean", 0.0);
    }

    // 13. Phase check: an inverted bass reads as cancelling in the sub.
    {
        auto k = track (KeelLink::kick, 3.0), b = track (KeelLink::bass, 3.0);
        // Bass = the kick's own low body: perfectly in phase.
        b->audio.makeCopyOf (k->audio);
        runPair (*k, *b, Order::kickFirst);
        const float inPhase = b->engine.kickBassCorrelation();
        auto k2 = track (KeelLink::kick, 3.0), b2 = track (KeelLink::bass, 3.0);
        b2->audio.makeCopyOf (k2->audio);
        b2->audio.applyGain (-1.0f);
        runPair (*k2, *b2, Order::kickFirst);
        const float inverted = b2->engine.kickBassCorrelation();
        check (inPhase > 0.8f && inverted < -0.8f, "sub phase check: in phase +1, inverted -1", inverted);
    }

    std::printf ("\n%s (%d failed)\n", failures == 0 ? "ALL PASSED" : "FAILURES", failures);
    return failures == 0 ? 0 : 1;
}
