// Offline checks of the Matte engine (no plug-in host needed). Exit code 0 = all passed.
#include "../Source/dsp/MatteEngine.h"
#include "../Source/Parameters.h"
#include <cstdio>
#include <random>

namespace
{
    int failures = 0;
    void check (bool ok, const char* what, double value = 0.0)
    {
        std::printf ("%s  %-70s %10.3f\n", ok ? "PASS" : "FAIL", what, value);
        if (! ok) ++failures;
    }

    constexpr int block = 512;
    const double twoPi = 2.0 * juce::MathConstants<double>::pi;

    // Harsh vocal-like test signal: a sawtooth voice with vibrato and phrasing, a fixed +10 dB
    // resonance at 3150 Hz, and 0.6 s bursts of +12 dB at 5200 Hz every 5 s.
    juce::AudioBuffer<float> harshVoice (double fs, double seconds, bool bursts = true)
    {
        const int n = (int) (seconds * fs);
        juce::AudioBuffer<float> b (2, n);
        juce::dsp::IIR::Filter<float> res, burst;
        res.coefficients = juce::dsp::IIR::Coefficients<float>::makePeakFilter (fs, 3150.0, 12.0, juce::Decibels::decibelsToGain (10.0f));
        burst.coefficients = juce::dsp::IIR::Coefficients<float>::makePeakFilter (fs, 5200.0, 10.0, juce::Decibels::decibelsToGain (12.0f));
        std::mt19937 rng (5);
        std::normal_distribution<float> noise (0.0f, 1.0f);
        double ph = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double t = i / fs;
            const double f0 = 220.0 * (1.0 + 0.01 * std::sin (twoPi * 5.5 * t)) * (std::fmod (t, 4.0) < 2.0 ? 1.0 : 1.25);
            ph += f0 / fs; ph -= std::floor (ph);
            float x = (float) (2.0 * ph - 1.0) * 0.2f + 0.002f * noise (rng);
            x = res.processSample (x);
            const float bx = burst.processSample (x);
            const bool inBurst = bursts && std::fmod (t, 5.0) > 3.0 && std::fmod (t, 5.0) < 3.6;
            const float env = (float) juce::jlimit (0.0, 1.0, 1.5 * std::sin (juce::MathConstants<double>::pi * std::fmod (t, 1.0)));
            x = (inBurst ? bx : x) * env;
            b.setSample (0, i, x);
            b.setSample (1, i, x);
        }
        return b;
    }

    void run (MatteEngine& e, juce::AudioBuffer<float>& buf, const MatteEngine::Params& p, const juce::AudioBuffer<float>* side = nullptr)
    {
        for (int s = 0; s < buf.getNumSamples(); s += block)
        {
            const int n = juce::jmin (block, buf.getNumSamples() - s);
            juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), buf.getNumChannels(), s, n);
            if (side != nullptr)
            {
                juce::AudioBuffer<float> sv (const_cast<float* const*> (side->getArrayOfReadPointers()), side->getNumChannels(), s, n);
                e.process (view, &sv, p);
            }
            else
                e.process (view, nullptr, p);
        }
    }

    // Average level (dB) of a narrow band around f, over [from, to) seconds, by a Goertzel-style DFT bank.
    double bandDb (const juce::AudioBuffer<float>& b, double fs, double f, double from, double to, int ch = 0)
    {
        const int i0 = (int) (from * fs), i1 = juce::jmin (b.getNumSamples(), (int) (to * fs));
        double total = 0.0;
        for (double ff = f * 0.97; ff <= f * 1.03; ff += f * 0.01)
        {
            const int frame = 4096;
            double sum = 0.0; int frames = 0;
            for (int s = i0; s + frame <= i1; s += frame)
            {
                double re = 0.0, im = 0.0;
                for (int i = 0; i < frame; ++i)
                {
                    const double w = 0.5 - 0.5 * std::cos (twoPi * (i + 0.5) / frame);
                    const double x = b.getSample (ch, s + i) * w;
                    re += x * std::cos (twoPi * ff * i / fs);
                    im -= x * std::sin (twoPi * ff * i / fs);
                }
                sum += re * re + im * im;
                ++frames;
            }
            total += frames > 0 ? sum / frames : 0.0;
        }
        return 10.0 * std::log10 (total + 1e-20);
    }

    double maxAbsDiffDelayed (const juce::AudioBuffer<float>& ref, const juce::AudioBuffer<float>& out, int delay, int skip)
    {
        double m = 0.0;
        for (int c = 0; c < ref.getNumChannels(); ++c)
            for (int i = skip; i < out.getNumSamples(); ++i)
                if (i - delay >= 0)
                    m = juce::jmax (m, (double) std::abs (out.getSample (c, i) - ref.getSample (c, i - delay)));
        return m;
    }

    bool finite (const juce::AudioBuffer<float>& b, float& peak)
    {
        peak = 0.0f;
        for (int c = 0; c < b.getNumChannels(); ++c)
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const float x = b.getSample (c, i);
                if (! std::isfinite (x)) return false;
                peak = juce::jmax (peak, std::abs (x));
            }
        return true;
    }

    const char* phaseName (MatteEngine::Phase p) { return p == MatteEngine::Phase::live ? "Live" : p == MatteEngine::Phase::natural ? "Natural" : "Linear"; }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    const double fs = 48000.0;
    const auto source = harshVoice (fs, 20.0);
    const MatteEngine::Phase phases[] = { MatteEngine::Phase::live, MatteEngine::Phase::natural, MatteEngine::Phase::linear };

    // 1. Depth 0 is a clean pass-through, delayed exactly by the reported latency.
    for (auto ph : phases)
    {
        MatteEngine e;
        e.prepare (fs, block, 2);
        MatteEngine::Params p;
        p.phase = ph;
        p.analysis.depthDb = 0.0f;
        p.analysis.brightnessKeep = false;
        auto buf = harshVoice (fs, 4.0);
        const auto ref = buf;
        run (e, buf, p);
        const double err = maxAbsDiffDelayed (ref, buf, e.latencyFor (p), 8192);
        char msg[128];
        std::snprintf (msg, sizeof msg, "%s: depth 0 nulls against the dry signal at latency %d (dB)", phaseName (ph), e.latencyFor (p));
        check (err < 1.0e-3, msg, 20.0 * std::log10 (err + 1e-12));
    }

    // 2. Static resonance and bursts are softened; everything else stays put.
    for (auto ph : phases)
    {
        MatteEngine e;
        e.prepare (fs, block, 2);
        MatteEngine::Params p;
        p.phase = ph;
        p.analysis.depthDb = 8.0f;
        p.autoGain = false;
        p.analysis.brightnessKeep = false;
        auto buf = source;
        run (e, buf, p);
        const int lat = e.latencyFor (p);
        juce::AudioBuffer<float> aligned (2, buf.getNumSamples());
        aligned.clear();
        for (int c = 0; c < 2; ++c)
            aligned.copyFrom (c, 0, buf, c, lat, buf.getNumSamples() - lat);

        auto change = [&] (double f, double a, double b) { return bandDb (aligned, fs, f, a, b) - bandDb (source, fs, f, a, b); };
        char msg[128];
        const double r3150 = change (3150.0, 6.0, 19.0);
        std::snprintf (msg, sizeof msg, "%s: fixed 3150 Hz resonance reduced by more than 2 dB", phaseName (ph));
        check (r3150 < -2.0, msg, r3150);
        const double rBurst = change (5200.0, 8.05, 8.55), rQuiet = change (5200.0, 6.0, 7.5);
        std::snprintf (msg, sizeof msg, "%s: 5200 Hz cut during a burst (dB)", phaseName (ph));
        check (rBurst < -1.5, msg, rBurst);
        std::snprintf (msg, sizeof msg, "%s: 5200 Hz left alone outside the bursts (dB)", phaseName (ph));
        check (std::abs (rQuiet) < 1.0, msg, rQuiet);
        for (double f : { 440.0, 1100.0, 7900.0 })
        {
            const double d = change (f, 6.0, 19.0);
            std::snprintf (msg, sizeof msg, "%s: %.0f Hz (no resonance) within 1 dB", phaseName (ph), f);
            check (std::abs (d) < 1.0, msg, d);
        }
    }

    // 3. Learn finds the persistent resonance.
    {
        MatteEngine e;
        e.prepare (fs, block, 2);
        MatteEngine::Params p;
        e.startLearn (10.0f);
        auto buf = source;
        run (e, buf, p);
        const bool finished = e.finishPendingLearn (p.analysis);
        check (finished, "Learn finishes after 10 s of programme");
        const auto nodes = e.map.getNodes();
        float best = 1.0e9f;
        for (auto& n : nodes) best = juce::jmin (best, std::abs (std::log2 (n.hz / 3150.0f)));
        check (! nodes.empty() && best < 1.0f / 6.0f, "Learn places a node within 1/6 octave of 3150 Hz (octaves off)", best);
        check ((int) nodes.size() <= rba::resonance::LearnMap::maxNodes, "Learn keeps at most 8 nodes", (double) nodes.size());

        // Locked nodes survive a relearn; deleted ones do not come back as locked.
        auto edited = nodes;
        for (auto& n : edited) { n.locked = true; n.cutDb = 3.3f; }
        e.map.setNodes (edited);
        e.startLearn (5.0f);
        auto again = source;
        run (e, again, p);
        e.finishPendingLearn (p.analysis);
        int keptLocked = 0;
        for (auto& n : e.map.getNodes()) keptLocked += (n.locked && std::abs (n.cutDb - 3.3f) < 1.0e-4f) ? 1 : 0;
        check (keptLocked == (int) edited.size(), "Relearn keeps every locked node unchanged", keptLocked);
    }

    // 4. Delta, Mix 0, Output.
    {
        MatteEngine e;
        e.prepare (fs, block, 2);
        MatteEngine::Params p;
        p.analysis.depthDb = 0.0f;
        p.delta = true;
        p.analysis.brightnessKeep = false;
        auto buf = harshVoice (fs, 3.0);
        run (e, buf, p);
        float peak = 0.0f;
        finite (buf, peak);
        check (peak < 1.0e-3f, "Delta with depth 0 is silent", juce::Decibels::gainToDecibels (peak, -200.0f));

        MatteEngine e2;
        e2.prepare (fs, block, 2);
        MatteEngine::Params q;
        q.mix = 0.0f;
        q.analysis.depthDb = 10.0f;
        auto b2 = harshVoice (fs, 3.0);
        const auto ref = b2;
        run (e2, b2, q);
        check (maxAbsDiffDelayed (ref, b2, e2.latencyFor (q), 4096) < 1.0e-5, "Mix 0 returns the dry signal");
    }

    // 5. Stability in every stereo mode, with the sidechain, at several sample rates.
    for (double rate : { 44100.0, 48000.0, 96000.0 })
        for (int st = 0; st < 3; ++st)
            for (auto ph : phases)
            {
                MatteEngine e;
                e.prepare (rate, block, 2);
                MatteEngine::Params p;
                p.phase = ph;
                p.stereo = (MatteEngine::Stereo) st;
                p.analysis.depthDb = 12.0f;
                p.analysis.focus = 0.0f;
                p.analysis.speed = 0.0f;
                auto buf = harshVoice (rate, 4.0);
                std::mt19937 rng (st);
                std::normal_distribution<float> noise (0.0f, 0.3f);
                for (int i = 0; i < buf.getNumSamples(); ++i)
                    buf.setSample (1, i, buf.getSample (1, i) * 0.6f + 0.1f * noise (rng));   // make it stereo
                auto side = harshVoice (rate, 4.0, false);
                p.external = st == 2;
                run (e, buf, p, &side);
                float peak = 0.0f;
                const bool ok = finite (buf, peak) && peak < 4.0f;
                char msg[128];
                std::snprintf (msg, sizeof msg, "%.0f Hz, %s, %s: output finite and bounded (peak)", rate,
                               Choices::stereo()[st].toRawUTF8(), phaseName (ph));
                check (ok, msg, peak);
            }

    // 6. Switching modes while running does not blow up, and latency follows the mode.
    {
        MatteEngine e;
        e.prepare (fs, block, 2);
        MatteEngine::Params p;
        auto buf = harshVoice (fs, 6.0);
        int s = 0, k = 0;
        bool ok = true;
        while (s < buf.getNumSamples())
        {
            p.phase = phases[(k++ / 40) % 3];
            const int n = juce::jmin (block, buf.getNumSamples() - s);
            juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), 2, s, n);
            e.process (view, nullptr, p);
            s += n;
        }
        float peak = 0.0f;
        ok = finite (buf, peak) && peak < 4.0f;
        check (ok, "Switching Live / Natural / Linear on the fly stays clean (peak)", peak);
        MatteEngine::Params q;
        q.phase = MatteEngine::Phase::live;    check (e.latencyFor (q) == 0, "Live latency is 0 samples");
        q.phase = MatteEngine::Phase::natural; check (e.latencyFor (q) == 512, "Natural latency is 512 samples at 48 kHz", e.latencyFor (q));
        q.phase = MatteEngine::Phase::linear;  check (e.latencyFor (q) == 1536, "Linear latency is 1536 samples at 48 kHz", e.latencyFor (q));
    }

    // 7. CPU: real-time factor of the Natural engine, stereo at 48 kHz.
    for (auto ph : phases)
    {
        MatteEngine e;
        e.prepare (fs, block, 2);
        MatteEngine::Params p;
        p.phase = ph;
        auto buf = source;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        run (e, buf, p);
        const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
        const double load = ms / (buf.getNumSamples() / fs * 1000.0) * 100.0;
        char msg[128];
        std::snprintf (msg, sizeof msg, "%s: CPU %% of one core, stereo 48 kHz (this machine)", phaseName (ph));
        check (load < 25.0, msg, load);
    }

    std::printf ("\n%s (%d failure%s)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
