// Offline checks of the Gravity engine (no plug-in host needed). Exit code 0 = all passed.
#include "../Source/dsp/GravityEngine.h"
#include "../Source/Parameters.h"
#include <cstdio>
#include <random>

namespace
{
    int failures = 0;
    void check (bool ok, const char* what, double value = 0.0)
    {
        std::printf ("%s  %-58s %10.3f\n", ok ? "PASS" : "FAIL", what, value);
        if (! ok) ++failures;
    }

    constexpr double fs = 48000.0;
    constexpr int block = 512;

    juce::AudioBuffer<float> sine (float freq, float amp, double seconds, int channels = 2)
    {
        const int n = (int) (seconds * fs);
        juce::AudioBuffer<float> b (channels, n);
        for (int i = 0; i < n; ++i)
        {
            const float s = amp * (float) std::sin (2.0 * juce::MathConstants<double>::pi * freq * i / fs);
            for (int c = 0; c < channels; ++c) b.setSample (c, i, s);
        }
        return b;
    }

    // Kick-and-hats style signal: decaying low bursts every beat over a quieter noise bed.
    juce::AudioBuffer<float> drums (double seconds)
    {
        const int n = (int) (seconds * fs);
        juce::AudioBuffer<float> b (2, n);
        std::mt19937 rng (7);
        std::normal_distribution<float> noise (0.0f, 1.0f);
        const int beat = (int) (fs * 0.5);
        for (int i = 0; i < n; ++i)
        {
            const int t = i % beat;
            const float env = std::exp (-(float) t / (float) (fs * 0.06));
            const float kick = 0.9f * env * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 55.0 * t / fs);
            const float bed = 0.05f * noise (rng) * (0.6f + 0.4f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 0.3 * i / fs));
            b.setSample (0, i, kick + bed);
            b.setSample (1, i, kick + bed * 0.9f);
        }
        return b;
    }

    void run (GravityEngine& e, juce::AudioBuffer<float>& buf, const GravityEngine::Params& p, const juce::AudioBuffer<float>* key = nullptr)
    {
        juce::AudioBuffer<float> keyChunk;
        for (int s = 0; s < buf.getNumSamples(); s += block)
        {
            const int n = juce::jmin (block, buf.getNumSamples() - s);
            juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), buf.getNumChannels(), s, n);
            if (key != nullptr)
            {
                keyChunk.setSize (key->getNumChannels(), n, false, false, true);
                for (int c = 0; c < key->getNumChannels(); ++c) keyChunk.copyFrom (c, 0, *key, c, s, n);
                e.process (view, &keyChunk, p);
            }
            else
                e.process (view, nullptr, p);
        }
    }

    double rmsDb (const juce::AudioBuffer<float>& b, int from, int to)
    {
        double s = 0.0;
        for (int c = 0; c < b.getNumChannels(); ++c)
            for (int i = from; i < to; ++i) s += (double) b.getSample (c, i) * b.getSample (c, i);
        s /= (double) b.getNumChannels() * (to - from);
        return 10.0 * std::log10 (s + 1e-20);
    }

    bool finite (const juce::AudioBuffer<float>& b)
    {
        for (int c = 0; c < b.getNumChannels(); ++c)
            for (int i = 0; i < b.getNumSamples(); ++i)
                if (! std::isfinite (b.getSample (c, i)) || std::abs (b.getSample (c, i)) > 8.0f) return false;
        return true;
    }

    GravityEngine::Params comp (int mode, float thr, float ratio)
    {
        GravityEngine::Params p;
        p.mode = mode;
        p.thresholdDb = thr;
        p.ratio = ratio;
        p.detector = 0.0f;
        return p;
    }
}

int main()
{
    // 1. Defaults are bit-exact.
    {
        GravityEngine e; e.prepare (fs, block, 2);
        auto in = drums (2.0), buf = in;
        run (e, buf, GravityEngine::Params {});
        float maxDiff = 0.0f;
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < in.getNumSamples(); ++i) maxDiff = juce::jmax (maxDiff, std::abs (in.getSample (c, i) - buf.getSample (c, i)));
        check (maxDiff == 0.0f, "defaults: output identical to input", maxDiff);
    }

    // 2. Static curve, feed-forward: -10 dBFS peak sine, threshold -20, 4:1 -> about 7.5 dB GR.
    double ffGr = 0.0;
    {
        GravityEngine e; e.prepare (fs, block, 2);
        auto buf = sine (1000.0f, juce::Decibels::decibelsToGain (-10.0f), 2.0);
        const double before = rmsDb (buf, 48000, 96000);
        run (e, buf, comp (GravityModes::vca, -20.0f, 4.0f));
        ffGr = before - rmsDb (buf, 48000, 96000);
        check (std::abs (ffGr - 7.5) < 0.8, "VCA feed-forward 4:1, 10 dB over -> ~7.5 dB GR", ffGr);
    }

    // 3. Feedback lands on the same static curve (within 1.5 dB).
    {
        GravityEngine e; e.prepare (fs, block, 2);
        auto buf = sine (1000.0f, juce::Decibels::decibelsToGain (-10.0f), 2.0);
        const double before = rmsDb (buf, 48000, 96000);
        auto p = comp (GravityModes::vca, -20.0f, 4.0f);
        p.topology = GravityEngine::Topology::feedback;
        run (e, buf, p);
        const double gr = before - rmsDb (buf, 48000, 96000);
        check (std::abs (gr - ffGr) < 1.5, "VCA feedback reaches the same curve", gr);
    }

    // 4. Vari-Mu is gentler than VCA at the same settings with a small overshoot; its ratio grows when pushed.
    {
        GravityEngine e; e.prepare (fs, block, 2);
        auto buf = sine (1000.0f, juce::Decibels::decibelsToGain (-17.0f), 2.0);
        const double before = rmsDb (buf, 48000, 96000);
        run (e, buf, comp (GravityModes::variMu, -20.0f, 4.0f));
        const double grSmall = before - rmsDb (buf, 48000, 96000);
        const double vcaSmall = GravityEngine::staticGainReduction (-17.0f, -20.0f, 4.0f, GravityModes::voice (GravityModes::vca));
        check (grSmall < vcaSmall, "Vari-Mu gentler than VCA just over the threshold", grSmall);
        const double slopeHigh = GravityEngine::staticGainReduction (0.0f, -20.0f, 4.0f, GravityModes::voice (GravityModes::variMu))
                               - GravityEngine::staticGainReduction (-6.0f, -20.0f, 4.0f, GravityModes::voice (GravityModes::variMu));
        check (slopeHigh / 6.0 > 0.6, "Vari-Mu reaches the full ratio when pushed hard", slopeHigh / 6.0);
    }

    // 5. Sync: 1/8 at 120 BPM = 250 ms.
    check (std::abs (GravityEngine::syncReleaseMs (Choices::syncBeats (6), 120.0) - 250.0f) < 0.01f, "Sync 1/8 at 120 BPM = 250 ms",
           GravityEngine::syncReleaseMs (Choices::syncBeats (6), 120.0));

    // 6. Release: recovery after a loud burst follows the release time (Manual 100 ms vs 1000 ms).
    {
        auto recovery = [] (float releaseMs)
        {
            GravityEngine e; e.prepare (fs, block, 2);
            auto buf = sine (1000.0f, 0.5f, 1.5);
            for (int c = 0; c < 2; ++c) buf.applyGain (c, 24000, buf.getNumSamples() - 24000, 0.1f);   // drop 20 dB at 0.5 s
            auto p = comp (GravityModes::digital, -30.0f, 10.0f);
            p.releaseMs = releaseMs;
            run (e, buf, p);
            return rmsDb (buf, 24000 + 4800, 24000 + 9600);   // 100..200 ms after the drop
        };
        const double fast = recovery (100.0f), slow = recovery (1000.0f);
        check (fast > slow + 3.0, "faster release recovers sooner", fast - slow);
    }

    // 7. Auto Gain level-matches the output to the input.
    {
        GravityEngine e; e.prepare (fs, block, 2);
        auto in = drums (8.0), buf = in;
        auto p = comp (GravityModes::vca, -24.0f, 4.0f);
        p.detector = 0.5f;
        p.autoGain = true;
        run (e, buf, p);
        const double diff = rmsDb (buf, (int) (fs * 6), (int) (fs * 8)) - rmsDb (in, (int) (fs * 6), (int) (fs * 8));
        check (std::abs (diff) < 1.0, "Auto Gain: output within 1 dB of the input", diff);
    }

    // 8. Glue / punch meters respond on a drum-like signal.
    {
        GravityEngine e; e.prepare (fs, block, 2);
        auto buf = drums (8.0);
        auto p = comp (GravityModes::vca, -26.0f, 4.0f);
        p.attackMs = 0.1f;
        run (e, buf, p);
        GravityEngine e2; e2.prepare (fs, block, 2);
        auto buf2 = drums (8.0);
        p.attackMs = 30.0f;
        run (e2, buf2, p);
        check (e.meters.punchLossDb.load() > e2.meters.punchLossDb.load() + 1.0f, "fast attack loses more punch than slow attack",
               e.meters.punchLossDb.load() - e2.meters.punchLossDb.load());
        check (e2.meters.glueDb.load() > 0.0f || e.meters.glueDb.load() > 0.0f, "glue meter shows reduced level swings", e.meters.glueDb.load());
    }

    // 9. Color adds harmonics but keeps the level (each mode), and every mode/topology/oversampling stays finite.
    for (int m = 0; m < GravityModes::numModes; ++m)
    {
        GravityEngine e; e.prepare (fs, block, 2);
        auto in = sine (200.0f, 0.3f, 1.0), buf = in;
        GravityEngine::Params p;
        p.mode = m;
        p.color = 1.0f;
        run (e, buf, p);
        double diff = 0.0;
        for (int i = 24000; i < 48000; ++i) diff += std::pow (buf.getSample (0, i) - in.getSample (0, i), 2.0);
        const double levelChange = rmsDb (buf, 24000, 48000) - rmsDb (in, 24000, 48000);
        juce::String what = "Color 100% changes the sound, keeps level: " + GravityModes::names()[m];
        check (diff > 1.0e-3 && std::abs (levelChange) < 2.0, what.toRawUTF8(), levelChange);
    }
    {
        bool allFinite = true;
        for (int m = 0; m < GravityModes::numModes; ++m)
            for (int topo = 0; topo < 2; ++topo)
                for (int os = 0; os < 3; ++os)
                    for (int rel = 0; rel < 3; ++rel)
                    {
                        GravityEngine e; e.prepare (fs, block, 2);
                        auto buf = drums (1.5);
                        buf.applyGain (4.0f);   // clipping-level input
                        auto p = comp (m, -30.0f, 20.0f);
                        p.topology = (GravityEngine::Topology) topo;
                        p.oversampling = os;
                        p.releaseMode = (GravityEngine::ReleaseMode) rel;
                        p.color = 1.0f;
                        p.mix = 0.6f;
                        p.makeupDb = 6.0f;
                        p.scHpfHz = 150.0f;
                        p.detector = 0.7f;
                        run (e, buf, p);
                        allFinite = allFinite && finite (buf);
                    }
        check (allFinite, "all modes x topologies x oversampling x release: stable");
    }

    // 10. External key: a silent track keyed by a loud signal is reduced; mono works.
    {
        GravityEngine e; e.prepare (fs, block, 2);
        auto buf = sine (300.0f, 0.1f, 1.0);
        const double before = rmsDb (buf, 24000, 48000);
        auto key = sine (100.0f, 0.9f, 1.0);
        auto p = comp (GravityModes::vca, -20.0f, 10.0f);
        p.externalKey = true;
        run (e, buf, p, &key);
        check (before - rmsDb (buf, 24000, 48000) > 6.0, "external key drives the gain reduction", before - rmsDb (buf, 24000, 48000));
    }
    {
        GravityEngine e; e.prepare (fs, block, 1);
        auto buf = sine (1000.0f, 0.5f, 1.0, 1);
        auto p = comp (GravityModes::diode, -20.0f, 4.0f);
        p.color = 0.5f;
        run (e, buf, p);
        check (finite (buf) && rmsDb (buf, 24000, 48000) < -6.0, "mono track compresses", rmsDb (buf, 24000, 48000));
    }

    std::printf ("\n%s (%d failure%s)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
