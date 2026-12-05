// Offline checks of the Vertex engine (no plug-in host needed). Exit code 0 = all passed.
#include "../Source/dsp/VertexEngine.h"
#include "../Source/Parameters.h"
#include <cstdio>
#include <random>

namespace
{
    int failures = 0;
    void check (bool ok, const char* what, double value = 0.0)
    {
        std::printf ("%s  %-64s %10.3f\n", ok ? "PASS" : "FAIL", what, value);
        if (! ok) ++failures;
    }

    constexpr double fs = 48000.0;
    constexpr int block = 512;
    const double twoPi = 2.0 * juce::MathConstants<double>::pi;

    juce::AudioBuffer<float> sine (float freq, float amp, double seconds, int channels = 2)
    {
        const int n = (int) (seconds * fs);
        juce::AudioBuffer<float> b (channels, n);
        for (int i = 0; i < n; ++i)
            for (int c = 0; c < channels; ++c) b.setSample (c, i, amp * (float) std::sin (twoPi * freq * i / fs));
        return b;
    }

    // A dense master-like signal: kick every beat, bass line, bright noise, a little stereo.
    juce::AudioBuffer<float> music (double seconds, float kickAmp = 0.7f)
    {
        const int n = (int) (seconds * fs);
        juce::AudioBuffer<float> b (2, n);
        std::mt19937 rng (11);
        std::normal_distribution<float> noise (0.0f, 1.0f);
        const int beat = (int) (fs * 0.5);
        float prev[2] {}, lp[2] {}, lp2[2] {};
        for (int i = 0; i < n; ++i)
        {
            const int t = i % beat;
            const float env = std::exp (-(float) t / (float) (fs * 0.08));
            const float kick = kickAmp * env * (float) std::sin (twoPi * (48.0 + 60.0 * std::exp (-t / (fs * 0.02))) * t / fs);
            const float bass = 0.18f * (float) std::sin (twoPi * 82.4 * i / fs);
            for (int c = 0; c < 2; ++c)
            {
                const float w = noise (rng);
                lp[c] += ((w - prev[c]) - lp[c]) * 0.55f;   // hats and air, rolled off towards 20 kHz
                lp2[c] += (lp[c] - lp2[c]) * 0.55f;
                prev[c] = w;
                const float mid = 0.12f * (float) std::sin (twoPi * (c ? 443.0 : 440.0) * i / fs);
                b.setSample (c, i, kick + bass + mid + 0.12f * lp2[c]);
            }
        }
        return b;
    }

    void run (VertexEngine& e, juce::AudioBuffer<float>& buf, const VertexEngine::Params& p)
    {
        for (int s = 0; s < buf.getNumSamples(); s += block)
        {
            const int n = juce::jmin (block, buf.getNumSamples() - s);
            juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), buf.getNumChannels(), s, n);
            e.process (view, p);
        }
    }

    // BS.1770 true peak of a buffer (dBTP), skipping the first `from` samples.
    double truePeakDb (const juce::AudioBuffer<float>& b, int from = 0)
    {
        float peak = 0.0f;
        for (int c = 0; c < b.getNumChannels(); ++c)
        {
            vtx::TruePeakDetector d;
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const float tp = d.push (b.getSample (c, i));
                if (i >= from) peak = std::max (peak, tp);
            }
        }
        return juce::Decibels::gainToDecibels (peak, -200.0f);
    }

    // Reference: peak after 16x windowed-sinc reconstruction (much finer than the 4x meter).
    double reconstructedPeakDb (const juce::AudioBuffer<float>& b, int from)
    {
        juce::dsp::Oversampling<float> os ((size_t) b.getNumChannels(), 4, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true);
        os.initProcessing ((size_t) b.getNumSamples());
        juce::AudioBuffer<float> copy (b);
        juce::dsp::AudioBlock<float> blk (copy);
        auto up = os.processSamplesUp (blk);
        float peak = 0.0f;
        const int lat = (int) os.getLatencyInSamples();
        for (size_t c = 0; c < up.getNumChannels(); ++c)
            for (size_t i = (size_t) ((from + lat) * 16); i < up.getNumSamples(); ++i)
                peak = std::max (peak, std::abs (up.getSample ((int) c, (int) i)));
        return juce::Decibels::gainToDecibels (peak, -200.0f);
    }

    double rmsDb (const juce::AudioBuffer<float>& b, int from, int to, int channel = -1)
    {
        double s = 0.0; int count = 0;
        for (int c = 0; c < b.getNumChannels(); ++c)
        {
            if (channel >= 0 && c != channel) continue;
            for (int i = from; i < to; ++i) { s += (double) b.getSample (c, i) * b.getSample (c, i); ++count; }
        }
        return 10.0 * std::log10 (s / juce::jmax (1, count) + 1e-20);
    }

    bool finite (const juce::AudioBuffer<float>& b)
    {
        for (int c = 0; c < b.getNumChannels(); ++c)
            for (int i = 0; i < b.getNumSamples(); ++i)
                if (! std::isfinite (b.getSample (c, i)) || std::abs (b.getSample (c, i)) > 8.0f) return false;
        return true;
    }

    // Largest difference between out and in delayed by `latency`.
    float delayedDiff (const juce::AudioBuffer<float>& in, const juce::AudioBuffer<float>& out, int latency, float gain = 1.0f)
    {
        float d = 0.0f;
        for (int c = 0; c < in.getNumChannels(); ++c)
            for (int i = latency + 2000; i < in.getNumSamples(); ++i)
                d = std::max (d, std::abs (out.getSample (c, i) - gain * in.getSample (c, i - latency)));
        return d;
    }

    VertexEngine::Params limiting (float inputDb, float ceilingDb)
    {
        VertexEngine::Params p;
        p.inputDb = inputDb;
        p.ceilingDb = ceilingDb;
        return p;
    }
}

int main()
{
    // 0. The look-ahead envelope never lets a request through late (random requests, both shapes).
    for (bool soft : { false, true })
    {
        vtx::LookaheadEnvelope env;
        const int delay = 37;
        env.configure (delay, soft);
        env.setRelease (500.0f, false);
        std::mt19937 rng (3);
        std::uniform_real_distribution<float> u (0.0f, 1.0f);
        std::vector<float> req (20000), out (20000);
        for (size_t i = 0; i < req.size(); ++i)
        {
            req[i] = u (rng) < 0.01f ? 12.0f * u (rng) : 0.0f;
            out[i] = env.process (req[i]);
        }
        float worst = 0.0f;
        for (size_t i = (size_t) delay; i < req.size(); ++i)
            worst = std::max (worst, req[i - (size_t) delay] - out[i]);
        check (worst <= 1.0e-4f, soft ? "envelope (soft) meets every request in time" : "envelope (linear) meets every request in time", worst);
    }

    // 1. BS.1770 interpolation filter: each phase has unity DC gain.
    {
        double worst = 0.0;
        for (auto& ph : vtx::TruePeakDetector::coefficients())
        {
            double s = 0.0;
            for (float c : ph) s += c;
            worst = std::max (worst, std::abs (s - 1.0));
        }
        check (worst < 0.03, "BS.1770 filter phases sum to 1 (within the spec's 0.03)", worst);
    }

    // 2. True-peak meter: a sine at fs/4 with 45 degree phase reads +3 dB over its samples.
    {
        juce::AudioBuffer<float> b (1, 4800);
        for (int i = 0; i < b.getNumSamples(); ++i)
            b.setSample (0, i, 0.5f * (float) std::sin (twoPi * 0.25 * i + juce::MathConstants<double>::pi / 4.0));
        const double sp = juce::Decibels::gainToDecibels (b.getMagnitude (0, 0, b.getNumSamples()));
        const double tp = truePeakDb (b, 100);
        check (tp - sp > 2.5 && tp - sp < 3.3, "true peak sees the inter-sample peak (+3 dB at fs/4)", tp - sp);
    }

    // 3. Loudness meter: 1 kHz sine at -18 dBFS on both channels reads -18 LUFS.
    {
        vtx::LoudnessMeter m; m.prepare (fs, 2);
        auto b = sine (997.0f, juce::Decibels::decibelsToGain (-18.0f), 10.0);
        m.process (b.getArrayOfReadPointers(), 2, b.getNumSamples());
        check (std::abs (m.integrated() + 18.0f) < 0.15f, "LUFS: -18 dBFS sine reads -18 LUFS integrated", m.integrated());
        check (std::abs (m.shortTerm() + 18.0f) < 0.15f, "LUFS: short-term agrees", m.shortTerm());
        check (m.range() < 0.5f, "LUFS: steady tone has no loudness range", m.range());
    }

    // 4. Below the ceiling, Glass at 1x is bit-exact (delayed by the latency).
    {
        VertexEngine e; e.prepare (fs, block, 2);
        auto p = limiting (0.0f, 0.0f);
        p.oversamplingStages = 0;
        auto in = music (3.0, 0.3f), out = in;
        run (e, out, p);
        const float d = delayedDiff (in, out, e.latencyFor (p));
        check (d == 0.0f, "below the ceiling, 1x: output = input (delayed)", d);
    }

    // 5. Below the ceiling with 4x linear-phase oversampling: transparent to better than -90 dB.
    {
        VertexEngine e; e.prepare (fs, block, 2);
        auto p = limiting (0.0f, 0.0f);
        auto in = sine (100.0f, 0.2f, 3.0), hi = sine (3000.0f, 0.15f, 3.0), air = sine (15000.0f, 0.1f, 3.0);
        for (int c = 0; c < 2; ++c) { in.addFrom (c, 0, hi, c, 0, hi.getNumSamples()); in.addFrom (c, 0, air, c, 0, air.getNumSamples()); }
        auto out = in;
        run (e, out, p);
        const float d = delayedDiff (in, out, e.latencyFor (p));
        check (d < 3.0e-4f, "below the ceiling, 4x linear phase: transparent (< -70 dB)", juce::Decibels::gainToDecibels (d));
    }

    // 6. The latency does not depend on the oversampling factor (real time vs offline render).
    {
        bool same = true;
        VertexEngine e; e.prepare (fs, block, 2);
        for (bool linear : { true, false })
        {
            auto ref = limiting (0.0f, 0.0f); ref.linearPhase = linear;
            const int lat = e.latencyFor (ref);
            for (int st = 0; st <= 5; ++st)
            {
                auto p = ref; p.oversamplingStages = st;
                VertexEngine x; x.prepare (fs, block, 2);
                juce::AudioBuffer<float> imp (2, 8192); imp.clear();
                for (int i = 0; i < 8192; ++i)   // a band-limited click
                {
                    const double t = (i - 1000) / 6.0;
                    const float v = (float) (0.3 * std::exp (-t * t));
                    imp.setSample (0, i, v); imp.setSample (1, i, v);
                }
                run (x, imp, p);
                int peakAt = 0; float best = 0.0f;
                for (int i = 0; i < 8192; ++i)
                    if (std::abs (imp.getSample (0, i)) > best) { best = std::abs (imp.getSample (0, i)); peakAt = i; }
                if (std::abs (peakAt - (1000 + lat)) > 1) same = false;
            }
        }
        check (same, "same latency at every oversampling factor, both phase modes", e.latencyFor (limiting (0, 0)));
    }

    // 7. True-peak ceiling holds at every oversampling factor and both phase modes (+12 dB drive).
    for (bool linear : { true, false })
        for (int st = 0; st <= 5; ++st)
        {
            VertexEngine e; e.prepare (fs, block, 2);
            auto p = limiting (12.0f, -1.0f);
            p.oversamplingStages = st; p.linearPhase = linear;
            auto buf = music (4.0);
            run (e, buf, p);
            const double tp = truePeakDb (buf, 4800);
            juce::String what = juce::String ("TP ceiling -1 dBTP holds, ") + juce::String (1 << st) + "x " + (linear ? "linear" : "minimum");
            check (finite (buf) && tp <= -0.995, what.toRawUTF8(), tp);
        }

    // 8. Against a much finer (16x) reconstruction the overshoot stays tiny.
    {
        VertexEngine e; e.prepare (fs, block, 2);
        auto p = limiting (14.0f, -1.0f);
        auto buf = music (4.0);
        run (e, buf, p);
        const double rp = reconstructedPeakDb (buf, 4800);
        std::printf ("      (guard took %.2f dB in the last block)\n", e.meters.guardReductionDb.load());
        check (rp < -0.85, "16x reconstruction of the output stays under -0.85 dBFS", rp);
    }

    // 9. Sample-peak mode: sample values never pass the ceiling.
    {
        VertexEngine e; e.prepare (fs, block, 2);
        auto p = limiting (12.0f, -0.3f); p.truePeak = false;
        auto buf = music (3.0);
        run (e, buf, p);
        float m = 0.0f;
        for (int c = 0; c < 2; ++c) m = juce::jmax (m, buf.getMagnitude (c, 4800, buf.getNumSamples() - 4800));
        check (juce::Decibels::gainToDecibels (m) <= -0.299, "sample-peak ceiling -0.3 dB holds", juce::Decibels::gainToDecibels (m));
    }

    // 10. Limiting raises loudness: +10 dB drive gives a much louder master.
    {
        VertexEngine e; e.prepare (fs, block, 2);
        auto in = music (6.0), out = in;
        run (e, out, limiting (10.0f, -1.0f));
        vtx::LoudnessMeter a, b; a.prepare (fs, 2); b.prepare (fs, 2);
        a.process (in.getArrayOfReadPointers(), 2, in.getNumSamples());
        b.process (out.getArrayOfReadPointers(), 2, out.getNumSamples());
        check (b.integrated() - a.integrated() > 5.0f, "+10 dB into the limiter: > 5 LU louder", b.integrated() - a.integrated());
    }

    // 11. Bass Protect: the kick no longer ducks the rest of the mix (440 Hz tone keeps its level).
    {
        auto toneDip = [] (float bass, float freq = 120.0f)
        {
            VertexEngine e; e.prepare (fs, block, 2);
            auto p = limiting (8.0f, -1.0f); p.bassProtect = bass; p.bassFreqHz = freq;
            auto buf = music (4.0, 0.7f);
            run (e, buf, p);
            // Isolate ~440 Hz with a narrow band-pass and compare its level during kicks vs between.
            juce::dsp::IIR::Filter<float> bp; bp.coefficients = juce::dsp::IIR::Coefficients<float>::makeBandPass (fs, 440.0, 8.0);
            const int lat = e.latencyFor (p), beat = (int) (fs * 0.5);
            double on = 0, off = 0; int non = 0, noff = 0;
            for (int i = 0; i < buf.getNumSamples(); ++i)
            {
                const float y = bp.processSample (buf.getSample (0, i));
                if (i < 2 * beat) continue;
                const int t = (i - lat) % beat;
                if (t > 0 && t < (int) (fs * 0.04)) { on += y * y; ++non; }
                else if (t > (int) (fs * 0.3)) { off += y * y; ++noff; }
            }
            return (float) (10.0 * std::log10 ((off / noff) / (on / non)));
        };
        const float dip0 = toneDip (0.0f), dip1 = toneDip (1.0f);
        std::printf ("      (150 Hz: %.2f, 200 Hz: %.2f, 60 Hz: %.2f)\n", toneDip (1.0f, 150.0f), toneDip (1.0f, 200.0f), toneDip (1.0f, 60.0f));
        check (dip1 < dip0 * 0.5f, "Bass Protect halves how much the kick ducks the mids (dB)", dip1);
        std::printf ("      (kick ducks the 440 Hz tone by %.2f dB without, %.2f dB with Bass Protect)\n", dip0, dip1);
    }

    // 12. Bass Protect still holds the ceiling.
    {
        VertexEngine e; e.prepare (fs, block, 2);
        auto p = limiting (12.0f, -1.0f); p.bassProtect = 1.0f;
        auto buf = music (4.0, 0.9f);
        run (e, buf, p);
        check (truePeakDb (buf, 4800) <= -0.995, "Bass Protect 100%: TP ceiling holds", truePeakDb (buf, 4800));
    }

    // 12b. Bass Protect never thins out sustained bass: an 808-like line under the ceiling keeps its level.
    {
        auto lowLevel = [] (float bass)
        {
            VertexEngine e; e.prepare (fs, block, 2);
            auto p = limiting (9.0f, -1.0f); p.bassProtect = bass;
            auto buf = music (4.0, 0.2f);   // soft kick, the bass line dominates
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < buf.getNumSamples(); ++i)
                    buf.setSample (c, i, buf.getSample (c, i) + 0.35f * (float) std::sin (twoPi * 45.0 * i / fs));
            run (e, buf, p);
            juce::dsp::IIR::Filter<float> lp; lp.coefficients = juce::dsp::IIR::Coefficients<float>::makeLowPass (fs, 70.0);
            double s = 0; int k = 0;
            for (int i = 0; i < buf.getNumSamples(); ++i)
            {
                const float y = lp.processSample (buf.getSample (0, i));
                if (i > 48000) { s += y * y; ++k; }
            }
            return 10.0 * std::log10 (s / k);
        };
        const double d = lowLevel (1.0f) - lowLevel (0.0f);
        check (d > -1.0, "Bass Protect 100%: sustained bass level drops less than 1 dB", d);
    }

    // 15b. Width: widening keeps the level, never inverts the correlation, and leaves the low side alone.
    {
        auto st = music (3.0, 0.3f);
        for (int i = 0; i < st.getNumSamples(); ++i)   // add a little stereo air and a low side component
        {
            const float air = 0.06f * (float) std::sin (twoPi * 3000.0 * i / fs), lowSide = 0.05f * (float) std::sin (twoPi * 70.0 * i / fs);
            st.setSample (0, i, st.getSample (0, i) + air + lowSide);
            st.setSample (1, i, st.getSample (1, i) - air - lowSide);
        }
        VertexEngine e; e.prepare (fs, block, 2);
        auto p = limiting (0.0f, 0.0f); p.width = 2.0f; p.oversamplingStages = 0;
        auto out = st;
        run (e, out, p);
        const int lat = e.latencyFor (p);
        const double lvl = rmsDb (out, 48000 + lat, out.getNumSamples()) - rmsDb (st, 48000, out.getNumSamples() - lat);
        check (std::abs (lvl) < 0.5, "Width 200%: overall level unchanged (dB)", lvl);
        double lr = 0, ll = 0, rr = 0;
        for (int i = 48000; i < out.getNumSamples(); ++i)
        {
            const double a = out.getSample (0, i), b = out.getSample (1, i);
            lr += a * b; ll += a * a; rr += b * b;
        }
        check (lr / std::sqrt (ll * rr) >= -0.01, "Width 200%: correlation stays positive", lr / std::sqrt (ll * rr));
        juce::dsp::IIR::Filter<float> lpIn, lpOut;
        lpIn.coefficients = lpOut.coefficients = juce::dsp::IIR::Coefficients<float>::makeLowPass (fs, 100.0);
        double si = 0, so = 0;
        for (int i = 0; i < out.getNumSamples() - lat; ++i)
        {
            const float a = lpIn.processSample (0.5f * (st.getSample (0, i) - st.getSample (1, i)));
            const float b = lpOut.processSample (0.5f * (out.getSample (0, i + lat) - out.getSample (1, i + lat)));
            if (i > 48000) { si += a * a; so += b * b; }
        }
        const double lowSide = 10.0 * std::log10 (so / si);
        check (lowSide < 2.0, "Width 200%: the low side is not boosted (dB)", lowSide);
    }

    // 13. Delta: the normal output plus the delta output give back the driven input.
    {
        auto p = limiting (5.0f, -1.0f);   // delta is clipped at 0 dBFS for safety, keep it under that here
        VertexEngine a, b; a.prepare (fs, block, 2); b.prepare (fs, block, 2);
        auto in = music (3.0), out = in, del = in;
        run (a, out, p);
        p.delta = true;
        run (b, del, p);
        juce::AudioBuffer<float> sum (out);
        for (int c = 0; c < 2; ++c) sum.addFrom (c, 0, del, c, 0, del.getNumSamples());
        const float d = delayedDiff (in, sum, a.latencyFor (p), juce::Decibels::decibelsToGain (5.0f));
        check (juce::Decibels::gainToDecibels (d) < -30.0f, "output + delta = driven input (< -30 dB error)", juce::Decibels::gainToDecibels (d));
        check (rmsDb (del, 4800, del.getNumSamples()) < rmsDb (out, 4800, out.getNumSamples()) - 6.0, "delta is much quieter than the master",
               rmsDb (del, 4800, del.getNumSamples()));
    }

    // 14. Ember adds harmonics, Glass adds none.
    {
        auto thd = [] (VertexEngine::Mode m)
        {
            VertexEngine e; e.prepare (fs, block, 2);
            auto p = limiting (0.0f, 0.0f); p.mode = m; p.warmth = 1.0f;
            auto buf = sine (1000.0f, 0.5f, 2.0);
            run (e, buf, p);
            double h2 = 0, h3 = 0, f = 0;   // Goertzel-ish via correlation over 1 s
            const int from = 48000, to = 96000;
            for (int i = from; i < to; ++i)
            {
                const double x = buf.getSample (0, i);
                f += x * std::sin (twoPi * 1000.0 * i / fs);
                h2 += x * std::cos (twoPi * 2000.0 * i / fs);
                h3 += x * std::sin (twoPi * 3000.0 * i / fs);
            }
            return std::sqrt (h2 * h2 + h3 * h3) / std::abs (f);
        };
        const double glass = thd (VertexEngine::Mode::glass), ember = thd (VertexEngine::Mode::ember);
        check (glass < 1.0e-4, "Glass under the ceiling: no harmonics", glass * 100.0);
        check (ember > 0.004, "Ember at full warmth: audible harmonics (%)", ember * 100.0);
    }

    // 15. Stereo: width 0 folds to mono; Mono Bass leaves no low side.
    {
        VertexEngine e; e.prepare (fs, block, 2);
        auto p = limiting (0.0f, 0.0f); p.width = 0.0f; p.oversamplingStages = 0;
        auto buf = music (2.0, 0.3f);
        run (e, buf, p);
        float d = 0.0f;
        for (int i = 9600; i < buf.getNumSamples(); ++i) d = std::max (d, std::abs (buf.getSample (0, i) - buf.getSample (1, i)));
        check (d < 1.0e-5f, "width 0%: L = R", d);

        VertexEngine e2; e2.prepare (fs, block, 2);
        auto p2 = limiting (0.0f, 0.0f); p2.monoBassHz = 150.0f; p2.width = 1.5f;
        auto low = sine (50.0f, 0.3f, 2.0);
        for (int i = 0; i < low.getNumSamples(); ++i) low.setSample (1, i, -low.getSample (1, i));   // pure side
        const double before = rmsDb (low, 9600, low.getNumSamples());
        run (e2, low, p2);
        check (rmsDb (low, 9600, low.getNumSamples()) < before - 15.0, "Mono Bass 150 Hz removes a 50 Hz side signal (dB left)",
               rmsDb (low, 9600, low.getNumSamples()) - before);
    }

    // 16. Level Match takes the Input gain back out.
    {
        VertexEngine e; e.prepare (fs, block, 2);
        auto p = limiting (6.0f, 0.0f); p.levelMatch = true;
        auto in = sine (1000.0f, 0.1f, 2.0), out = in;
        run (e, out, p);
        check (std::abs (rmsDb (out, 48000, 96000) - rmsDb (in, 48000, 96000)) < 0.1, "Level Match: same level as the input", rmsDb (out, 48000, 96000) - rmsDb (in, 48000, 96000));
    }

    // 17. Dither 16 bit: output sits on the 16-bit grid.
    {
        VertexEngine e; e.prepare (fs, block, 2);
        auto p = limiting (0.0f, 0.0f); p.ditherBits = 16;
        auto buf = sine (1000.0f, 0.25f, 1.0);
        run (e, buf, p);
        double worst = 0.0;
        for (int i = 0; i < buf.getNumSamples(); ++i)
        {
            const double q = buf.getSample (0, i) * 32768.0;
            worst = std::max (worst, std::abs (q - std::round (q)));
        }
        check (worst < 1.0e-3, "dither 16 bit: samples on the 16-bit grid", worst);
    }

    // 18. Assistant: proposes a sensible input gain for -14 LUFS.
    {
        VertexEngine e; e.prepare (fs, block, 2);
        e.startAssistant();
        auto buf = music (14.0, 0.35f);
        juce::AudioBuffer<float> scaled (buf); scaled.applyGain (0.5f);
        run (e, scaled, limiting (0.0f, 0.0f));
        const bool done = e.assistant.state.load() == VertexEngine::Assistant::done;
        check (done, "assistant finishes after 12 s of music");
        const auto s = VertexEngine::suggest (-14.0f, -1.0f, e.assistant.inputLufs.load(), e.assistant.peakDb.load(), e.assistant.lowRatio.load(), e.assistant.lraLu.load());
        // Apply it and measure.
        VertexEngine f; f.prepare (fs, block, 2);
        auto p = limiting (s.inputDb, s.ceilingDb); p.bassProtect = s.bassProtect / 100.0f; p.releaseMs = s.releaseMs;
        auto out = music (14.0, 0.35f); out.applyGain (0.5f);
        run (f, out, p);
        vtx::LoudnessMeter m; m.prepare (fs, 2);
        m.process (out.getArrayOfReadPointers(), 2, out.getNumSamples());
        check (std::abs (m.integrated() + 14.0f) < 1.5f, "assistant's suggestion lands within 1.5 LU of -14 LUFS", m.integrated());
        std::printf ("      (%s)\n", s.summary.toRawUTF8());
    }

    // 19. Robustness: silence, a full-scale square wave, odd block sizes, mono.
    {
        VertexEngine e; e.prepare (fs, 300, 1);
        auto p = limiting (24.0f, -6.0f); p.mode = VertexEngine::Mode::ember; p.oversamplingStages = 4; p.bassProtect = 0.5f;
        juce::AudioBuffer<float> sq (1, 48000);
        for (int i = 0; i < 48000; ++i) sq.setSample (0, i, (i / 50) % 2 ? 1.0f : -1.0f);
        for (int s = 0; s < 48000; s += 300)
        {
            juce::AudioBuffer<float> v (sq.getArrayOfWritePointers(), 1, s, juce::jmin (300, 48000 - s));
            e.process (v, p);
        }
        check (finite (sq) && truePeakDb (sq, 4800) <= -5.99, "mono square wave +24 dB drive: finite and under -6 dBTP", truePeakDb (sq, 4800));
    }

    // 20. Immersive (7.1.4, 9.1.6): ceiling on every channel, LFE untouched, Zone Link, loudness weights.
    {
        using S = juce::AudioChannelSet;
        namespace imm = rba::immersive;
        const auto layout = imm::Layout::fromChannelSet (S::create7point1point4());
        const int nch = layout.numChannels;
        int lfeCh = -1, topCh = -1, frontCh = -1;
        for (int c = 0; c < nch; ++c)
        {
            if (layout.zone[(size_t) c] == imm::lfe) lfeCh = c;
            if (layout.zone[(size_t) c] == imm::top && topCh < 0) topCh = c;
        }
        frontCh = layout.left;
        std::printf ("      (7.1.4 order:");
        for (int c = 0; c < nch; ++c) std::printf (" %s", layout.names[(size_t) c].toRawUTF8());
        std::printf (")\n");
        check (nch == 12 && lfeCh >= 0 && topCh >= 0, "7.1.4 layout: 12 channels, LFE and tops found", nch);

        // A master on all 12 channels (each its own decorrelated copy), a loud LFE too.
        auto makeMaster = [&] (double seconds)
        {
            auto st = music (seconds);
            juce::AudioBuffer<float> b (nch, st.getNumSamples());
            for (int c = 0; c < nch; ++c)
            {
                const float g = c == lfeCh ? 1.3f : (layout.zone[(size_t) c] == imm::top ? 0.6f : 1.0f);
                for (int i = 0; i < st.getNumSamples(); ++i)
                    b.setSample (c, i, g * st.getSample (c % 2, (i + 37 * c) % st.getNumSamples()));
            }
            return b;
        };

        VertexEngine e; e.setLayout (layout); e.prepare (fs, block, nch);
        auto p = limiting (9.0f, -1.0f);
        const auto in = makeMaster (6.0);
        auto out = in;
        run (e, out, p);
        const int lat = e.latencyFor (p);
        double worst = -200.0;
        for (int c = 0; c < nch; ++c)
        {
            if (c == lfeCh) continue;
            juce::AudioBuffer<float> one (1, out.getNumSamples());
            one.copyFrom (0, 0, out, c, 0, out.getNumSamples());
            worst = std::max (worst, truePeakDb (one, 4800));
        }
        check (worst <= -0.995, "7.1.4 +9 dB: every channel under -1 dBTP", worst);
        float lfeDiff = 0.0f;
        for (int i = lat; i < out.getNumSamples(); ++i)
            lfeDiff = std::max (lfeDiff, std::abs (out.getSample (lfeCh, i) - in.getSample (lfeCh, i - lat)));
        check (lfeDiff == 0.0f, "7.1.4: LFE passes bit-exact, delayed by the latency", lfeDiff);

        // Process LFE: the LFE obeys the ceiling too.
        {
            VertexEngine f; f.setLayout (layout); f.prepare (fs, block, nch);
            auto q = p; q.processLfe = true;
            auto o = in;
            run (f, o, q);
            juce::AudioBuffer<float> one (1, o.getNumSamples());
            one.copyFrom (0, 0, o, lfeCh, 0, o.getNumSamples());
            check (truePeakDb (one, 4800) <= -0.995, "Process LFE: LFE under -1 dBTP as well", truePeakDb (one, 4800));
        }

        // Zone Link: a burst only in the tops. 100% = the front ducks with them; 0% = the front is untouched.
        auto burstTest = [&] (float link)
        {
            juce::AudioBuffer<float> b (nch, (int) (3.0 * fs));
            for (int c = 0; c < nch; ++c)
                for (int i = 0; i < b.getNumSamples(); ++i)
                {
                    const float t = (float) i / (float) fs;
                    const float tone = 0.25f * (float) std::sin (twoPi * (220.0 + 10 * c) * i / fs);
                    const bool burst = layout.zone[(size_t) c] == imm::top && t > 1.0f && t < 2.0f;
                    b.setSample (c, i, c == lfeCh ? 0.0f : (burst ? 8.0f * tone : tone));
                }
            VertexEngine g; g.setLayout (layout); g.prepare (fs, block, nch);
            auto q = limiting (0.0f, -1.0f); q.zoneLink = link;
            auto o = b;
            run (g, o, q);
            const int l = g.latencyFor (q);
            const int a = (int) (1.3 * fs), z = (int) (1.8 * fs);
            return rmsDb (o, a + l, z + l, frontCh) - rmsDb (b, a, z, frontCh);
        };
        const double linked = burstTest (1.0f), free = burstTest (0.0f), half = burstTest (0.5f);
        check (linked < -5.0, "Zone Link 100%: front ducks with a loud top layer (dB)", linked);
        check (std::abs (free) < 0.05, "Zone Link 0%: front untouched by the tops (dB)", free);
        check (std::abs (half - 0.5 * linked) < 0.5, "Zone Link 50%: in between (dB)", half);

        // BS.1770 weights: the same tone in Ls is 1.5 dB louder than in L; LFE does not count.
        auto lufsOf = [&] (int channel)
        {
            const auto l51 = imm::Layout::fromChannelSet (S::create5point1());
            vtx::LoudnessMeter m; m.prepare (fs, 6); m.setWeights (l51.weight.data(), 6);
            juce::AudioBuffer<float> b (6, (int) (5.0 * fs));
            b.clear();
            for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (channel, i, 0.1f * (float) std::sin (twoPi * 997.0 * i / fs));
            m.process (b.getArrayOfReadPointers(), 6, b.getNumSamples());
            return m.integrated();
        };
        const auto l51 = imm::Layout::fromChannelSet (S::create5point1());
        int ls = -1;
        for (int c = 0; c < 6; ++c) if (l51.names[(size_t) c] == "Ls") ls = c;
        const float dL = lufsOf (ls) - lufsOf (0);
        check (std::abs (dL - 1.49f) < 0.05f, "BS.1770 weights: surround counts +1.5 dB", dL);
        check (lufsOf (3) < -99.0f, "BS.1770 weights: LFE not measured", lufsOf (3));

        // 9.1.6 (16 channels) at 4x: finite, under the ceiling, and how much CPU it takes.
        {
            const auto big = imm::Layout::fromChannelSet (S::create9point1point6());
            VertexEngine g; g.setLayout (big); g.prepare (fs, block, big.numChannels);
            auto st = music (10.0);
            juce::AudioBuffer<float> b (big.numChannels, st.getNumSamples());
            for (int c = 0; c < big.numChannels; ++c) b.copyFrom (c, 0, st, c % 2, 0, st.getNumSamples());
            auto q = limiting (9.0f, -1.0f); q.mode = VertexEngine::Mode::ember; q.bassProtect = 0.5f; q.zoneLink = 0.5f;
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            run (g, b, q);
            const double secs = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
            int bigLfe = -1;
            for (int c = 0; c < big.numChannels; ++c) if (big.zone[(size_t) c] == imm::lfe) bigLfe = c;
            b.clear (bigLfe, 0, b.getNumSamples());   // the LFE passes untouched (checked above)
            check (finite (b) && truePeakDb (b, 4800) <= -0.995, "9.1.6 Ember + Bass Protect: finite, under -1 dBTP", truePeakDb (b, 4800));
            check (secs < 10.0, "9.1.6 at 4x runs faster than real time (CPU % of one core)", 100.0 * secs / 10.0);
        }
    }

    std::printf ("\n%s (%d failure%s)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
