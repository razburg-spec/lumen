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

    // Amplitude of one frequency (Goertzel-style projection) over [from, to).
    double toneAmp (const juce::AudioBuffer<float>& b, double freq, int from, int to)
    {
        double re = 0.0, im = 0.0;
        for (int i = from; i < to; ++i)
        {
            const double w = 2.0 * juce::MathConstants<double>::pi * freq * i / fs;
            re += b.getSample (0, i) * std::cos (w);
            im += b.getSample (0, i) * std::sin (w);
        }
        return 2.0 * std::sqrt (re * re + im * im) / (to - from);
    }

    struct Character { double drumGr, punchLoss, thdDb, attackMs, releaseMs, kickDuckDb; };

    // How a mode behaves with Color at 0, all controls identical: what the mode itself does.
    Character measureMode (int mode)
    {
        Character c {};
        {   // Drum bus: average gain reduction and crest-factor loss.
            GravityEngine e; e.prepare (fs, block, 2);
            auto buf = drums (6.0);
            GravityEngine::Params p; p.mode = mode; p.thresholdDb = -24.0f; p.ratio = 4.0f; p.attackMs = 10.0f; p.releaseMs = 200.0f; p.detector = 0.3f;
            auto in = buf;
            run (e, buf, p);
            const int a = (int) (2.0 * fs), b = buf.getNumSamples();
            c.drumGr = rmsDb (in, a, b) - rmsDb (buf, a, b);
            auto crest = [&] (const juce::AudioBuffer<float>& x) { return juce::Decibels::gainToDecibels (x.getMagnitude (a, b - a)) - rmsDb (x, a, b); };
            c.punchLoss = crest (in) - crest (buf);
            // Bed level right after a kick vs between kicks: how much the kick ducks the rest.
            const int beat = (int) (fs * 0.5);
            double after = 0.0, before = 0.0; int na = 0;
            for (int k = 4; k < 11; ++k)
            {
                after += rmsDb (buf, k * beat + (int) (0.10 * fs), k * beat + (int) (0.16 * fs)) - rmsDb (in, k * beat + (int) (0.10 * fs), k * beat + (int) (0.16 * fs));
                before += rmsDb (buf, k * beat + (int) (0.42 * fs), k * beat + (int) (0.48 * fs)) - rmsDb (in, k * beat + (int) (0.42 * fs), k * beat + (int) (0.48 * fs));
                ++na;
            }
            c.kickDuckDb = (before - after) / na;
        }
        {   // Harmonics while compressing a 100 Hz tone by about 8 dB.
            GravityEngine e; e.prepare (fs, block, 1);
            auto buf = sine (100.0f, 0.5f, 2.0, 1);
            GravityEngine::Params p; p.mode = mode; p.thresholdDb = -20.0f; p.ratio = 4.0f; p.attackMs = 10.0f; p.releaseMs = 200.0f; p.detector = 1.0f;
            run (e, buf, p);
            const int a = (int) fs, b = a + (int) fs;
            const double f1 = toneAmp (buf, 100.0, a, b);
            double h = 0.0;
            for (int k = 2; k <= 7; ++k) h += std::pow (toneAmp (buf, 100.0 * k, a, b), 2.0);
            c.thdDb = 20.0 * std::log10 (std::sqrt (h) / f1 + 1e-9);
        }
        {   // Attack and release: a 1 kHz burst 20 dB over the threshold.
            GravityEngine e; e.prepare (fs, block, 1);
            const int n = (int) (2.0 * fs), on = (int) (0.5 * fs), off = (int) (1.0 * fs);
            juce::AudioBuffer<float> buf (1, n);
            for (int i = 0; i < n; ++i)
                buf.setSample (0, i, (i >= on && i < off ? 0.5f : 0.05f) * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * i / fs));
            GravityEngine::Params p; p.mode = mode; p.thresholdDb = -26.0f; p.ratio = 4.0f; p.attackMs = 10.0f; p.releaseMs = 200.0f; p.detector = 0.0f;
            std::vector<float> gr ((size_t) n);
            for (int s = 0; s < n; s += 64)
            {
                juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), 1, s, juce::jmin (64, n - s));
                e.process (view, nullptr, p);
                for (int i = s; i < juce::jmin (n, s + 64); ++i) gr[(size_t) i] = e.meters.gainReductionDb.load();
            }
            const float full = gr[(size_t) off - 1];
            int i = on; while (i < off && gr[(size_t) i] < 0.63f * full) ++i;
            c.attackMs = (i - on) * 1000.0 / fs;
            const float low = gr[(size_t) n - 1];
            int j = off; while (j < n && gr[(size_t) j] > low + 0.37f * (full - low)) ++j;
            c.releaseMs = (j - off) * 1000.0 / fs;
        }
        return c;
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
    // 1. Defaults are bit-exact: the input, delayed by exactly the latency the engine reports
    //    (the dry path is aligned with the oversampled Color path, so a Color move never shifts time).
    {
        GravityEngine e; e.prepare (fs, block, 2);
        auto in = drums (2.0), buf = in;
        const GravityEngine::Params defaults {};
        const int lat = e.latencyFor (defaults);
        run (e, buf, defaults);
        float maxDiff = 0.0f;
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < in.getNumSamples(); ++i)
                maxDiff = juce::jmax (maxDiff, std::abs ((i >= lat ? in.getSample (c, i - lat) : 0.0f) - buf.getSample (c, i)));
        check (maxDiff == 0.0f, "defaults: output identical to input (after the reported latency)", maxDiff);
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
        auto p = comp (GravityModes::digital, -26.0f, 4.0f);   // the meter itself: no gain-element colour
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

    // 12. Mode character with identical settings and Color 0: each mode must sound clearly different.
    {
        std::printf ("\n  mode        drum GR  punch loss  kick duck    THD     attack  release\n");
        std::vector<Character> ch;
        for (int m = 0; m < GravityModes::numModes; ++m)
        {
            ch.push_back (measureMode (m));
            const auto& c = ch.back();
            std::printf ("  %-10s %6.2f dB %8.2f dB %8.2f dB %7.1f dB %6.1f ms %6.0f ms\n", GravityModes::names()[m].toRawUTF8(),
                         c.drumGr, c.punchLoss, c.kickDuckDb, c.thdDb, c.attackMs, c.releaseMs);
        }
        std::printf ("\n");
        // Every pair of modes differs clearly in at least one audible respect.
        double weakest = 1e9;
        for (size_t a = 0; a < ch.size(); ++a)
            for (size_t b = a + 1; b < ch.size(); ++b)
            {
                const double d = std::max ({ std::abs (ch[a].drumGr - ch[b].drumGr) / 1.5,
                                               std::abs (ch[a].punchLoss - ch[b].punchLoss) / 1.5,
                                               std::abs (ch[a].kickDuckDb - ch[b].kickDuckDb) / 1.5,
                                               std::abs (ch[a].thdDb - ch[b].thdDb) / 10.0,
                                               std::abs (std::log2 ((ch[a].attackMs + 0.5) / (ch[b].attackMs + 0.5))),
                                               std::abs (std::log2 ((ch[a].releaseMs + 5.0) / (ch[b].releaseMs + 5.0))) });
                weakest = juce::jmin (weakest, d);
            }
        check (weakest >= 1.0, "modes clearly distinct (weakest pair score)", weakest);
    }

    // 13. Immersive (7.1.4, 9.1.6): LFE untouched, Zone Link, Link groups across instances.
    {
        using S = juce::AudioChannelSet;
        namespace imm = rba::immersive;
        const auto layout = imm::Layout::fromChannelSet (S::create7point1point4());
        const int nch = layout.numChannels;
        int lfeCh = -1;
        for (int c = 0; c < nch; ++c) if (layout.zone[(size_t) c] == imm::lfe) lfeCh = c;
        const auto st = drums (4.0);
        juce::AudioBuffer<float> in (nch, st.getNumSamples());
        for (int c = 0; c < nch; ++c)
            for (int i = 0; i < st.getNumSamples(); ++i)
                in.setSample (c, i, st.getSample (c % 2, (i + 53 * c) % st.getNumSamples()));

        auto renderImm = [&] (const juce::AudioBuffer<float>& src, const GravityEngine::Params& p, const imm::Layout& l)
        {
            GravityEngine e; e.setLayout (l); e.prepare (fs, block, l.numChannels);
            juce::AudioBuffer<float> out (src);
            run (e, out, p);
            return out;
        };
        // The latency the engine reports for a setting (the dry path is aligned with the oversampled Color path).
        auto latencyOf = [&] (const GravityEngine::Params& p, const imm::Layout& l)
        {
            GravityEngine e; e.setLayout (l); e.prepare (fs, block, l.numChannels);
            return e.latencyFor (p);
        };
        auto p = comp (GravityModes::diode, -24.0f, 4.0f);
        p.color = 0.4f; p.makeupDb = 4.0f; p.mix = 0.8f;
        auto out = renderImm (in, p, layout);
        const int pLat = latencyOf (p, layout);
        float lfeDiff = 0.0f;
        for (int i = 0; i < out.getNumSamples(); ++i)
            lfeDiff = std::max (lfeDiff, std::abs (out.getSample (lfeCh, i) - (i >= pLat ? in.getSample (lfeCh, i - pLat) : 0.0f)));
        check (lfeDiff == 0.0f && finite (out), "7.1.4: LFE passes bit-exact, delayed by the latency (Color, Mix, Makeup too)", lfeDiff);
        auto p2 = p; p2.makeupDb = 0.0f; p2.color = 0.0f; p2.mix = 1.0f;
        auto o1 = renderImm (in, p2, layout);
        double drop = 1.0e9;   // the least-compressed speaker
        for (int c = 0; c < nch; ++c)
        {
            if (c == lfeCh) continue;
            juce::AudioBuffer<float> a (1, out.getNumSamples()), b (1, out.getNumSamples());
            a.copyFrom (0, 0, in, c, 0, a.getNumSamples()); b.copyFrom (0, 0, o1, c, 0, b.getNumSamples());
            drop = std::min (drop, (double) (rmsDb (a, 48000, a.getNumSamples()) - rmsDb (b, 48000, b.getNumSamples())));
        }
        check (drop > 2.0, "7.1.4: every speaker compressed", drop);

        auto q = p2; q.processLfe = true;
        auto o2 = renderImm (in, q, layout);
        float lfeChange = 0.0f;
        for (int i = 0; i < o2.getNumSamples(); ++i)
            lfeChange = std::max (lfeChange, std::abs (o2.getSample (lfeCh, i) - in.getSample (lfeCh, i)));
        check (lfeChange > 0.01f, "Process LFE: the LFE is compressed too", lfeChange);

        // Zone Link: hits only in the tops; a steady tone in front well under the threshold.
        auto linkTest = [&] (float link)
        {
            juce::AudioBuffer<float> b (nch, (int) (3.0 * fs));
            const auto hits = drums (3.0);
            for (int c = 0; c < nch; ++c)
                for (int i = 0; i < b.getNumSamples(); ++i)
                {
                    float v = 0.0f;
                    if (layout.zone[(size_t) c] == imm::top) v = hits.getSample (0, i);
                    else if (layout.zone[(size_t) c] == imm::front) v = 0.02f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 300.0 * i / fs);
                    b.setSample (c, i, v);
                }
            auto r = comp (GravityModes::digital, -24.0f, 4.0f);
            r.zoneLink = link;
            auto o = renderImm (b, r, layout);
            const int l = latencyOf (r, layout);
            double e = 0.0, ref = 0.0;
            for (int i = 9600; i < b.getNumSamples() - l; ++i)
            {
                const double d = o.getSample (layout.left, i + l) - b.getSample (layout.left, i);
                e += d * d; ref += (double) b.getSample (layout.left, i) * b.getSample (layout.left, i);
            }
            return 10.0 * std::log10 (e / ref + 1e-20);
        };
        const double linked = linkTest (1.0f), free = linkTest (0.0f);
        check (linked > free + 20.0, "Zone Link 100%: front ducks with the tops' hits (error dB)", linked);
        check (free < -60.0, "Zone Link 0%: front untouched by the tops' hits (error dB)", free);

        // Link group: two instances, A loud drums, B a quiet tone. Linked, B follows A's reduction;
        // when A goes silent, B recovers (no latch).
        auto groupTest = [&] (int group, double& recoveredDb)
        {
            GravityEngine a, b;
            a.prepare (fs, block, 2); b.prepare (fs, block, 2);
            auto pa = comp (GravityModes::digital, -24.0f, 4.0f); pa.linkGroup = group;
            auto pb = pa;
            auto da = drums (4.0);
            da.clear (0, (int) (2.5 * fs), da.getNumSamples() - (int) (2.5 * fs));
            da.clear (1, (int) (2.5 * fs), da.getNumSamples() - (int) (2.5 * fs));
            auto tb = sine (300.0f, 0.02f, 4.0);
            const auto tbIn = tb;
            for (int s = 0; s < da.getNumSamples(); s += block)
            {
                const int n = juce::jmin (block, da.getNumSamples() - s);
                juce::AudioBuffer<float> va (da.getArrayOfWritePointers(), 2, s, n), vb (tb.getArrayOfWritePointers(), 2, s, n);
                a.process (va, nullptr, pa);
                b.process (vb, nullptr, pb);
            }
            auto ratioDb = [&] (int from, int to)
            {
                double e = 0.0, r = 0.0;
                for (int i = from; i < to; ++i) { e += tb.getSample (0, i) * tb.getSample (0, i); r += tbIn.getSample (0, i) * tbIn.getSample (0, i); }
                return 10.0 * std::log10 (r / (e + 1e-20));
            };
            recoveredDb = ratioDb ((int) (3.5 * fs), (int) (4.0 * fs));
            return ratioDb ((int) (0.5 * fs), (int) (2.4 * fs));
        };
        double rec1 = 0.0, rec0 = 0.0;
        const double grLinked = groupTest (1, rec1), grAlone = groupTest (0, rec0);
        check (grLinked > 3.0, "Link group: quiet instance compressed by the loud one (dB)", grLinked);
        check (std::abs (grAlone) < 0.01, "Link off: quiet instance untouched (dB)", grAlone);
        check (std::abs (rec1) < 0.1, "Link group: recovers when the loud one goes quiet (dB)", rec1);

        // 9.1.6, everything on: finite, CPU.
        {
            const auto big = imm::Layout::fromChannelSet (S::create9point1point6());
            juce::AudioBuffer<float> b (big.numChannels, (int) (10.0 * fs));
            const auto d = drums (10.0);
            for (int c = 0; c < big.numChannels; ++c) b.copyFrom (c, 0, d, c % 2, 0, d.getNumSamples());
            auto r = comp (GravityModes::variMu, -24.0f, 4.0f);
            r.color = 0.6f; r.oversampling = 2; r.zoneLink = 0.5f; r.autoGain = true; r.mix = 0.7f;
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            auto o = renderImm (b, r, big);
            const double secs = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
            check (finite (o), "9.1.6 Vari-Mu, Color 4x, Auto Gain: stable");
            check (secs < 10.0, "9.1.6 Color 4x runs faster than real time (CPU % of one core)", 100.0 * secs / 10.0);
        }
    }

    std::printf ("\n%s (%d failure%s)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
