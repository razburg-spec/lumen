// Offline checks of the Velum engine (no plug-in host needed). Exit code 0 = all passed.
#include "../Source/dsp/VelumEngine.h"
#include "../Source/Parameters.h"
#include <cstdio>
#include <random>

namespace
{
    int failures = 0;
    void check (bool ok, const char* what, double value = 0.0)
    {
        std::printf ("%s  %-66s %10.3f\n", ok ? "PASS" : "FAIL", what, value);
        if (! ok) ++failures;
    }

    constexpr double fs = 48000.0;
    constexpr int block = 512;
    const double twoPi = 2.0 * juce::MathConstants<double>::pi;
    constexpr double vowelSec = 0.30, sibSec = 0.15;

    // A synthetic singer: voiced vowels (200 Hz buzz through two formants) alternating with
    // sibilants (noise with a strong resonance at 6.5 kHz and a weaker one at 3.8 kHz).
    juce::AudioBuffer<float> voice (double seconds, float gain = 1.0f, int channels = 2)
    {
        const int n = (int) (seconds * fs);
        juce::AudioBuffer<float> b (channels, n);
        std::mt19937 rng (7);
        std::normal_distribution<float> noise (0.0f, 1.0f);
        velum::Biquad f1, f2, s1, s2;
        f1.setBandPass (fs, 700.0, 1.0); f2.setBandPass (fs, 1200.0, 1.0);
        s1.setBandPass (fs, 6500.0, 0.6); s2.setBandPass (fs, 3800.0, 0.7);
        const int period = (int) ((vowelSec + sibSec) * fs), vowel = (int) (vowelSec * fs);
        double ph = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const int t = i % period;
            float x;
            if (t < vowel)
            {
                ph += 200.0 / fs; if (ph >= 1.0) ph -= 1.0;
                const float saw = (float) (2.0 * ph - 1.0);
                const float env = juce::jmin (1.0f, t / 480.0f) * juce::jmin (1.0f, (vowel - t) / 480.0f);
                x = env * (0.35f * saw + 1.2f * f1.process (saw) + 0.8f * f2.process (saw));
            }
            else
            {
                const int u = t - vowel, len = period - vowel;
                const float env = juce::jmin (1.0f, u / 240.0f) * juce::jmin (1.0f, (len - u) / 240.0f);
                const float w = noise (rng);
                x = env * (0.05f * w + 1.6f * s1.process (w) + 0.6f * s2.process (w));
            }
            for (int c = 0; c < channels; ++c) b.setSample (c, i, 0.25f * gain * x);
        }
        return b;
    }

    void run (VelumEngine& e, juce::AudioBuffer<float>& buf, const VelumEngine::Params& p)
    {
        for (int s = 0; s < buf.getNumSamples(); s += block)
        {
            const int len = juce::jmin (block, buf.getNumSamples() - s);
            juce::AudioBuffer<float> slice (buf.getArrayOfWritePointers(), buf.getNumChannels(), s, len);
            e.process (slice, p);
        }
    }

    // Energy (dB) of channel 0 inside the vowel or sibilant parts, skipping the first second and
    // compensating `latency` samples.
    double segmentDb (const juce::AudioBuffer<float>& b, bool sibilant, int latency, int startSkip = (int) fs, int vowelSkip = 600)
    {
        const int period = (int) ((vowelSec + sibSec) * fs), vowel = (int) (vowelSec * fs);
        double e = 0.0;
        for (int i = startSkip; i < b.getNumSamples(); ++i)
        {
            const int src = i - latency;
            if (src < 0) continue;
            const int t = src % period;
            const bool isSib = t >= vowel + 600 && t < period - 600;
            const bool isVow = t >= vowelSkip && t < vowel - 600;
            if ((sibilant && isSib) || (! sibilant && isVow))
                e += (double) b.getSample (0, i) * b.getSample (0, i);
        }
        return 10.0 * std::log10 (e + 1e-20);
    }

    // The 6.5 kHz resonance only (what a de-esser should reduce most).
    juce::AudioBuffer<float> band65 (const juce::AudioBuffer<float>& b)
    {
        auto o = b;
        velum::Biquad f;
        f.setBandPass (fs, 6500.0, 0.5);
        for (int i = 0; i < o.getNumSamples(); ++i) o.setSample (0, i, f.process (o.getSample (0, i)));
        return o;
    }

    double maxDiff (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, int latency)
    {
        double m = 0.0;
        for (int c = 0; c < a.getNumChannels(); ++c)
            for (int i = latency; i < a.getNumSamples(); ++i)
                m = juce::jmax (m, (double) std::abs (a.getSample (c, i) - b.getSample (c, i - latency)));
        return m;
    }

    bool finite (const juce::AudioBuffer<float>& b)
    {
        for (int c = 0; c < b.getNumChannels(); ++c)
            for (int i = 0; i < b.getNumSamples(); ++i)
                if (! std::isfinite (b.getSample (c, i))) return false;
        return true;
    }

    VelumEngine::Params base (VelumEngine::Mode m, float amount)
    {
        VelumEngine::Params p;
        p.mode = m;
        p.amount = amount;
        p.single = { 6500.0f, 0.8f, 12.0f, -8.0f };
        p.sh = { 3800.0f, 0.8f, 10.0f, -8.0f };
        p.s = { 6500.0f, 0.7f, 10.0f, -8.0f };
        return p;
    }

    struct Result { double sibCut, vowelChange, resCut; };

    Result measure (const VelumEngine::Params& p, float gain = 1.0f, const VelumEngine::LearnMap* m = nullptr, int vowelSkip = 600)
    {
        VelumEngine e;
        e.prepare (fs, block, 2);
        if (m) e.setMap (*m);
        auto in = voice (6.0, gain);
        auto out = in;
        run (e, out, p);
        const int lat = e.latencyFor (p);
        return { segmentDb (in, true, 0) - segmentDb (out, true, lat),
                 segmentDb (out, false, lat, (int) fs, vowelSkip) - segmentDb (in, false, 0, (int) fs, vowelSkip),
                 segmentDb (band65 (in), true, 0) - segmentDb (band65 (out), true, lat) };
    }
}

int main()
{
    using Mode = VelumEngine::Mode;
    using Phase = VelumEngine::Phase;

    // 1. Opens transparent.
    for (auto ph : { Phase::zeroLatency, Phase::natural, Phase::linear })
    {
        VelumEngine e;
        e.prepare (fs, block, 2);
        auto p = base (Mode::sense, 0.0f);
        p.phase = ph;
        auto in = voice (3.0);
        auto out = in;
        run (e, out, p);
        const double d = maxDiff (out, in, e.latencyFor (p));
        check (d < 1.0e-5, ph == Phase::zeroLatency ? "Amount 0, Zero Latency: output = input"
                         : ph == Phase::natural ? "Amount 0, Natural: output = input (after latency)"
                                                : "Amount 0, Linear: output = input (after latency)", d);
    }

    // 2. Reported latency is the real delay (impulse).
    for (auto ph : { Phase::natural, Phase::linear })
    {
        VelumEngine e;
        e.prepare (fs, block, 2);
        auto p = base (Mode::single, 0.6f);
        p.phase = ph;
        juce::AudioBuffer<float> b (2, 8192);
        b.clear();
        b.setSample (0, 100, 1.0f); b.setSample (1, 100, 1.0f);
        run (e, b, p);
        int peakAt = 0;
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (std::abs (b.getSample (0, i)) > std::abs (b.getSample (0, peakAt))) peakAt = i;
        check (peakAt - 100 == e.latencyFor (p), ph == Phase::natural ? "Natural latency matches the report" : "Linear latency matches the report",
               peakAt - 100);
    }

    // 3. Single and Dual cut the sibilants, leave the vowels.
    {
        auto r = measure (base (Mode::single, 0.7f));
        check (r.resCut > 6.0, "Single 6.5 kHz, Amount 70: the 6.5 kHz resonance down > 6 dB", r.resCut);
        check (r.sibCut > 3.0, "Single: whole sibilants down > 3 dB", r.sibCut);
        check (std::abs (r.vowelChange) < 0.5, "Single: vowels unchanged (< 0.5 dB)", r.vowelChange);
        auto pw = base (Mode::single, 0.7f);
        pw.wide = true;
        r = measure (pw, 1.0f, nullptr, (int) (0.25 * fs));   // the whole voice recovers within the release time
        check (r.sibCut > 3.0, "Single Wide: sibilants down > 3 dB", r.sibCut);
        check (std::abs (r.vowelChange) < 0.5, "Single Wide: vowels unchanged after the release", r.vowelChange);
        r = measure (base (Mode::dual, 0.7f));
        check (r.sibCut > 4.0, "Dual (3.8k + 6.5k), Amount 70: whole sibilants down > 4 dB", r.sibCut);
        check (std::abs (r.vowelChange) < 0.5, "Dual: vowels unchanged", r.vowelChange);
        auto low = measure (base (Mode::single, 0.3f));
        auto high = measure (base (Mode::single, 1.0f));
        check (high.resCut > low.resCut + 1.5, "More Amount, more cut", high.resCut - low.resCut);
    }

    // 4. Level independent: 20 dB quieter input, similar cut.
    {
        auto loud = measure (base (Mode::single, 0.7f), 1.0f);
        auto quiet = measure (base (Mode::single, 0.7f), 0.1f);
        check (std::abs (loud.sibCut - quiet.sibCut) < 1.0, "Same cut at -20 dB input (within 1 dB)", loud.resCut - quiet.resCut);
    }

    // 5. Learn finds the singer's sibilant regions.
    VelumEngine::LearnMap learned;
    {
        VelumEngine e;
        e.prepare (fs, block, 2);
        auto v = voice (16.0, 1.0f, 1);
        bool ok = false;
        learned = e.analyse (v.getReadPointer (0), v.getNumSamples(), ok);
        check (ok, "Learn produced a map", learned.numBands);
        double best = 10.0;
        for (int b = 0; b < learned.numBands; ++b)
        {
            best = juce::jmin (best, std::abs (std::log2 (learned.bands[(size_t) b].freq / 6500.0)));
            std::printf ("      band %d: %.0f Hz  %.2f oct  weight %.2f  typical %.1f dB\n", b, learned.bands[(size_t) b].freq,
                         learned.bands[(size_t) b].octaves, learned.bands[(size_t) b].rangeDb, learned.bands[(size_t) b].typicalRel);
        }
        check (best < 1.0 / 6.0, "A learned band sits on the 6.5 kHz resonance (< 1/6 oct)", best);
    }
    {
        auto r = measure (base (Mode::sense, 0.7f), 1.0f, &learned);
        check (r.resCut > 5.0, "Sense (learned), Amount 70: resonance down > 5 dB", r.resCut);
        check (r.sibCut > 3.0, "Sense: whole sibilants down > 3 dB", r.sibCut);
        check (std::abs (r.vowelChange) < 0.5, "Sense: vowels unchanged", r.vowelChange);
        auto pl = base (Mode::sense, 0.7f);
        pl.phase = Phase::linear;
        r = measure (pl, 1.0f, &learned);
        check (r.resCut > 6.0, "Sense Linear: resonance down > 6 dB", r.resCut);
        check (std::abs (r.vowelChange) < 0.5, "Sense Linear: vowels unchanged", r.vowelChange);
        auto pz = base (Mode::sense, 0.7f);
        pz.phase = Phase::zeroLatency;
        r = measure (pz, 1.0f, &learned);
        check (r.resCut > 5.0, "Sense Zero Latency: resonance down > 5 dB", r.resCut);
    }

    // 6. Learn through the real-time path (background thread).
    {
        VelumEngine e;
        e.prepare (fs, block, 2);
        e.startLearn();
        auto v = voice (26.0);
        auto p = base (Mode::sense, 0.0f);
        for (int s = 0; s < v.getNumSamples(); s += block)
        {
            const int len = juce::jmin (block, v.getNumSamples() - s);
            juce::AudioBuffer<float> slice (v.getArrayOfWritePointers(), 2, s, len);
            e.process (slice, p);
            if ((s / block) % 8 == 0) juce::Thread::sleep (1);
        }
        for (int i = 0; i < 300 && e.learnState.load() == VelumEngine::learnListening; ++i) juce::Thread::sleep (10);
        std::printf ("      learn state %d, progress %.2f\n", e.learnState.load(), e.learnProgress.load());
        check (e.learnState.load() == VelumEngine::learnDone && e.mapValid.load(), "Real-time Learn finished with a map", e.map().numBands);
    }

    // 7. Listen + processed = input; M/S and Follow stay finite.
    {
        VelumEngine e1, e2;
        e1.prepare (fs, block, 2); e2.prepare (fs, block, 2);
        auto p = base (Mode::dual, 0.8f);
        p.follow = 0.0f;
        auto in = voice (3.0), a = in, b = in;
        run (e1, a, p);
        p.listen = true;
        run (e2, b, p);
        const int lat = e1.latencyFor (p);
        double m = 0.0;
        for (int i = lat; i < in.getNumSamples(); ++i)
            m = juce::jmax (m, (double) std::abs (a.getSample (0, i) + b.getSample (0, i) - in.getSample (0, i - lat)));
        check (m < 1.0e-4, "Listen (what is removed) + output = input", m);
    }
    {
        VelumEngine e;
        e.prepare (fs, block, 2);
        auto p = base (Mode::sense, 1.0f);
        p.midSide = true; p.follow = 1.0f;
        auto in = voice (4.0);
        for (int i = 0; i < in.getNumSamples(); ++i) in.setSample (1, i, in.getSample (1, i) * 0.6f);
        run (e, in, p);
        check (finite (in), "Mid-Side + full Follow: finite output");
        auto r = measure ([] { auto q = base (Mode::single, 0.7f); q.follow = 1.0f; return q; }());
        check (r.resCut > 6.0, "Single with full Follow: resonance down > 6 dB", r.resCut);
    }

    {
        // Per band Solo / Bypass (0.2.0).
        auto runWith = [] (VelumEngine::Params p, double secs = 3.0)
        {
            VelumEngine e;
            e.prepare (fs, block, 2);
            auto b = voice (secs);
            run (e, b, p);
            return b;
        };
        const auto in = voice (3.0);
        for (auto ph : { VelumEngine::Phase::natural, VelumEngine::Phase::linear })
        {
            auto p = base (Mode::dual, 0.9f);
            p.follow = 0.0f; p.phase = ph;
            VelumEngine probe; probe.prepare (fs, block, 2);
            const int lat = probe.latencyFor (p);
            const bool lin = ph == VelumEngine::Phase::linear;

            auto off = p; off.bypass = { true, true };
            {
                const auto o = runWith (off);
                double m = 0.0;
                for (int k = lat; k < in.getNumSamples(); ++k) m = juce::jmax (m, (double) std::abs (o.getSample (0, k) - in.getSample (0, k - lat)));
                check (m < 1.0e-4, lin ? "Linear: both bands bypassed = untouched" : "Both bands bypassed = untouched", m);
            }

            auto delta = p; delta.listen = true;
            auto both = delta; both.solo = { true, true };
            const auto d = runWith (delta), s2 = runWith (both);
            double m = 0.0;
            for (int i = 0; i < in.getNumSamples(); ++i) m = juce::jmax (m, (double) std::abs (d.getSample (0, i) - s2.getSample (0, i)));
            check (m < 1.0e-4, lin ? "Linear: Delta + Solo on all bands = Delta" : "Delta + Solo on all bands = Delta", m);

            auto shOnly = delta; shOnly.solo = { true, false };
            auto sOnly = delta; sOnly.solo = { false, true };
            const auto a = runWith (shOnly), b = runWith (sOnly);
            m = 0.0;
            for (int i = 0; i < in.getNumSamples(); ++i) m = juce::jmax (m, (double) std::abs (a.getSample (0, i) + b.getSample (0, i) - d.getSample (0, i)));
            check (m < 1.0e-4, "Delta: Sh solo + S solo = everything removed", m);

            auto soloS = p; soloS.solo = { false, true };
            const auto so = runWith (soloS);
            const double sib = segmentDb (so, true, lat), vow = segmentDb (so, false, lat);
            check (sib - vow > 6.0, "Solo S alone: sibilants dominate (band content)", sib - vow);
            check (segmentDb (in, true, 0) - sib > 1.0, "Solo S alone: quieter than the full signal", segmentDb (in, true, 0) - sib);

            auto bypS = p; bypS.bypass = { false, true };
            const auto by = runWith (bypS), full = runWith (p);
            const double cutFull = segmentDb (band65 (in), true, 0) - segmentDb (band65 (full), true, lat);
            const double cutBy = segmentDb (band65 (in), true, 0) - segmentDb (band65 (by), true, lat);
            check (cutFull - cutBy > 2.0, "Bypass S: less taken at 6.5 kHz than with both bands", cutFull - cutBy);
        }
        // Wide Single: Delta + Solo = Delta.
        auto w = base (Mode::single, 0.8f); w.wide = true; w.follow = 0.0f; w.listen = true;
        auto ws = w; ws.solo[0] = true;
        const auto a = runWith (w), b = runWith (ws);
        double m = 0.0;
        for (int i = 0; i < a.getNumSamples(); ++i) m = juce::jmax (m, (double) std::abs (a.getSample (0, i) - b.getSample (0, i)));
        check (m < 1.0e-4, "Wide: Delta + Solo = Delta", m);
    }

    std::printf ("\n%s (%d failed)\n", failures == 0 ? "ALL PASSED" : "FAILURES", failures);
    return failures == 0 ? 0 : 1;
}
