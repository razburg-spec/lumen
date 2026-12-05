// Offline checks of the Razor engine (no plug-in host needed). Exit code 0 = all passed.
#include "../Source/dsp/RazorEngine.h"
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

    using Params = RazorEngine::Params;

    juce::AudioBuffer<float> sine (double freq, float amp, double seconds, int channels = 2)
    {
        const int n = (int) (seconds * fs);
        juce::AudioBuffer<float> b (channels, n);
        for (int i = 0; i < n; ++i)
            for (int c = 0; c < channels; ++c) b.setSample (c, i, amp * (float) std::sin (twoPi * freq * i / fs));
        return b;
    }

    // Kick and snare hits over a sustained bass line and a little noise.
    juce::AudioBuffer<float> drums (double seconds, float hitAmp = 0.9f, float bassAmp = 0.35f)
    {
        const int n = (int) (seconds * fs);
        juce::AudioBuffer<float> b (2, n);
        std::mt19937 rng (7);
        std::normal_distribution<float> noise (0.0f, 1.0f);
        const int beat = (int) (fs * 0.5);
        float lp1 = 0, lp2 = 0;
        for (int i = 0; i < n; ++i)
        {
            const int t = i % beat;
            const float env = std::exp (-(float) t / (float) (fs * 0.012));
            lp1 += (noise (rng) - lp1) * 0.5f;   // noise rolled off well below 20 kHz
            lp2 += (lp1 - lp2) * 0.5f;
            const float hit = hitAmp * env * (0.6f * (float) std::sin (twoPi * 180.0 * t / fs) + 0.7f * lp2);
            const float bass = bassAmp * (float) std::sin (twoPi * 55.0 * i / fs);
            for (int c = 0; c < 2; ++c)
                b.setSample (c, i, hit + bass + 0.01f * lp2);
        }
        return b;
    }

    void run (RazorEngine& e, juce::AudioBuffer<float>& buf, const Params& p)
    {
        for (int s = 0; s < buf.getNumSamples(); s += block)
        {
            const int n = juce::jmin (block, buf.getNumSamples() - s);
            juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), buf.getNumChannels(), s, n);
            e.process (view, p);
        }
    }

    juce::AudioBuffer<float> render (const juce::AudioBuffer<float>& in, const Params& p, int* latency = nullptr)
    {
        RazorEngine e;
        e.prepare (fs, block, in.getNumChannels());
        juce::AudioBuffer<float> out (in);
        run (e, out, p);
        if (latency) *latency = e.latencyFor (p);
        return out;
    }

    float peak (const juce::AudioBuffer<float>& b, int from = 0, int to = -1)
    {
        float pk = 0.0f;
        to = to < 0 ? b.getNumSamples() : to;
        for (int c = 0; c < b.getNumChannels(); ++c)
            for (int i = from; i < to; ++i) pk = std::max (pk, std::abs (b.getSample (c, i)));
        return pk;
    }

    double rmsDb (const juce::AudioBuffer<float>& b, int from, int to)
    {
        double s = 0.0; int count = 0;
        for (int c = 0; c < b.getNumChannels(); ++c)
            for (int i = from; i < to; ++i) { s += (double) b.getSample (c, i) * b.getSample (c, i); ++count; }
        return 10.0 * std::log10 (s / juce::jmax (1, count) + 1e-20);
    }

    // RMS of (out - gain * in delayed by latency), relative to the input RMS (dB).
    double nullDb (const juce::AudioBuffer<float>& in, const juce::AudioBuffer<float>& out, int latency, int from, int to, float gain = 1.0f)
    {
        double d = 0.0, r = 0.0;
        for (int c = 0; c < in.getNumChannels(); ++c)
            for (int i = from; i < to; ++i)
            {
                const double x = gain * in.getSample (c, i - latency);
                const double e = out.getSample (c, i) - x;
                d += e * e; r += x * x;
            }
        return 10.0 * std::log10 ((d + 1e-30) / (r + 1e-30));
    }

    bool finite (const juce::AudioBuffer<float>& b)
    {
        for (int c = 0; c < b.getNumChannels(); ++c)
            for (int i = 0; i < b.getNumSamples(); ++i)
                if (! std::isfinite (b.getSample (c, i)) || std::abs (b.getSample (c, i)) > 4.0f) return false;
        return true;
    }

    // Spectrum of channel 0 (Blackman-Harris, N = 8192) from `from`: power per bin.
    std::vector<double> spectrum (const juce::AudioBuffer<float>& b, int from)
    {
        constexpr int order = 13, N = 1 << order;
        juce::dsp::FFT fft (order);
        std::vector<float> data (2 * N, 0.0f);
        for (int i = 0; i < N; ++i)
        {
            const double w = 0.35875 - 0.48829 * std::cos (twoPi * i / N) + 0.14128 * std::cos (2 * twoPi * i / N) - 0.01168 * std::cos (3 * twoPi * i / N);
            data[(size_t) i] = (float) (w * b.getSample (0, from + i));
        }
        fft.performFrequencyOnlyForwardTransform (data.data());
        std::vector<double> p (N / 2);
        for (int i = 0; i < N / 2; ++i) p[(size_t) i] = (double) data[(size_t) i] * data[(size_t) i];
        return p;
    }

    double bandPower (const std::vector<double>& p, int bin, int halfWidth = 4)
    {
        double s = 0.0;
        for (int i = juce::jmax (1, bin - halfWidth); i <= juce::jmin ((int) p.size() - 1, bin + halfWidth); ++i) s += p[(size_t) i];
        return s;
    }

    // Harmonic levels (dB re the fundamental) of a sine at an exact bin.
    double harmonicDb (const std::vector<double>& p, int fundamentalBin, int h)
    {
        return 10.0 * std::log10 (bandPower (p, fundamentalBin * h) / bandPower (p, fundamentalBin) + 1e-30);
    }

    // Aliasing: everything that is neither DC, the fundamental nor one of its in-band harmonics (dB re fundamental).
    double aliasDb (const std::vector<double>& p, int f0)
    {
        std::vector<bool> used (p.size(), false);
        for (int h = 1; h * f0 < (int) p.size(); ++h)
            for (int i = juce::jmax (0, h * f0 - 6); i <= juce::jmin ((int) p.size() - 1, h * f0 + 6); ++i) used[(size_t) i] = true;
        for (int i = 0; i < 8; ++i) used[(size_t) i] = true;
        double alias = 0.0;
        for (size_t i = 0; i < p.size(); ++i) if (! used[i]) alias += p[i];
        return 10.0 * std::log10 (alias / bandPower (p, f0) + 1e-30);
    }
}

int main()
{
    const double binHz = fs / 8192.0;

    // 1. The curve family: bounded by the ceiling, monotonic, unity below the knee, hard at 0 and round at 100.
    {
        bool bounded = true, monotonic = true, unity = true;
        for (float shape : { 0.0f, 0.2f, 0.5f, 1.0f })
            for (float warmth : { 0.0f, 0.6f, 1.0f })
            {
                float prev = -10.0f;
                for (float x = -4.0f; x <= 4.0f; x += 0.001f)
                {
                    const float y = RazorEngine::curve (x, shape, warmth);
                    bounded &= std::abs (y) <= 1.0f + 1.0e-6f;
                    monotonic &= y >= prev - 1.0e-6f;
                    prev = y;
                    if (std::abs (x) < RazorEngine::kneeStart (shape) * (1.0f - 0.5f * warmth) * (1.0f - 0.3f * warmth) - 0.01f)
                        unity &= std::abs (y - x) < 1.0e-6f;
                }
            }
        check (bounded, "curve stays within the ceiling at every Shape and Warmth");
        check (monotonic, "curve is monotonic (never folds back)");
        check (unity, "curve is untouched below the knee");
        check (std::abs (RazorEngine::curve (0.99f, 0.0f, 0.0f) - 0.99f) < 1e-7f && std::abs (RazorEngine::curve (1.5f, 0.0f, 0.0f) - 1.0f) < 1e-7f, "Shape 0 is a hard clip");
        check (RazorEngine::curve (0.5f, 1.0f, 0.0f) < 0.49f, "Shape 100 already rounds at half the ceiling", RazorEngine::curve (0.5f, 1.0f, 0.0f));
    }

    // 2. Defaults: a track that stays under the knee passes through cleanly (only the oversampling filters touch it).
    {
        auto in = drums (2.0, 0.45f, 0.2f);
        int lat = 0;
        auto out = render (in, Params(), &lat);
        const double nd = nullDb (in, out, lat, 4000, in.getNumSamples());
        check (nd < -50.0, "defaults, peaks under the knee: output nulls against the input (dB)", nd);   // 4x filters' top octave
    }

    // 3. Latency: the same at every oversampling factor, and it is the true delay.
    {
        bool same = true, exact = true;
        int ref = -1;
        for (int stages = 0; stages <= 5; ++stages)
        {
            Params p;
            p.oversamplingStages = juce::jmin (stages, 4);
            p.renderStages = stages;
            p.offline = true;
            auto in = sine (1000.0, 0.25f, 0.5);
            int lat = 0;
            auto out = render (in, p, &lat);
            if (ref < 0) ref = lat;
            same &= lat == ref;
            const double nd = nullDb (in, out, lat, 4000, in.getNumSamples());
            exact &= nd < (stages <= 2 ? -80.0 : -40.0);   // the 8x+ filter cascades round off a little
            std::printf ("      %2dx: latency %d samples, null %.1f dB (lat-1 %.1f, lat+1 %.1f, level %.4f dB)\n", 1 << stages, lat, nd,
                         nullDb (in, out, lat - 1, 4000, in.getNumSamples()), nullDb (in, out, lat + 1, 4000, in.getNumSamples()),
                         rmsDb (out, 4000, in.getNumSamples()) - rmsDb (in, 4000, in.getNumSamples()));
        }
        check (same, "latency is the same at 1x .. 32x", ref);
        check (exact, "reported latency is the real delay at every factor");
    }

    // 4. The ceiling holds on a loud, driven track (Lock on), and nearly without Lock.
    for (int stages : { 0, 2, 4 })
    {
        auto in = drums (3.0);
        Params p;
        p.driveDb = 12.0f;
        p.ceilingDb = -1.0f;
        p.oversamplingStages = stages;
        auto out = render (in, p);
        const double pk = juce::Decibels::gainToDecibels (peak (out, 2000));
        juce::String what = "Drive +12, ceiling -1, " + juce::String (1 << stages) + "x: output peak (dBFS) <= -1";
        check (pk <= -1.0 + 1.0e-4 && finite (out), what.toRawUTF8(), pk);
        p.lock = false;
        auto open = render (in, p);
        const double pk2 = juce::Decibels::gainToDecibels (peak (open, 2000));
        what = "  same without Lock: overshoot from the filters only (dB over the ceiling)";
        check (pk2 + 1.0 < (stages == 0 ? 0.01 : 2.5), what.toRawUTF8(), pk2 + 1.0);
    }

    // 5. Shape: hard clipping makes more high harmonics than the rounded curve at the same depth.
    {
        const int f0 = 37;   // 216.8 Hz
        auto in = sine (f0 * binHz, 0.5f, 1.0);
        double h7[2] {};
        int idx = 0;
        for (float shape : { 0.0f, 1.0f })
        {
            Params p;
            p.driveDb = 9.0f;
            p.shape = shape;
            auto sp = spectrum (render (in, p), 20000);
            h7[idx++] = harmonicDb (sp, f0, 7);
        }
        check (h7[0] > h7[1] + 6.0, "Shape 0 vs 100: 7th harmonic at least 6 dB stronger when hard (dB)", h7[0] - h7[1]);
    }

    // 6. Warmth adds even harmonics; at 0 they are absent.
    {
        const int f0 = 37;
        auto in = sine (f0 * binHz, 0.5f, 1.0);
        double h2[2] {};
        int idx = 0;
        for (float warmth : { 0.0f, 1.0f })
        {
            Params p;
            p.driveDb = 6.0f;
            p.shape = 0.5f;
            p.warmth = warmth;
            auto sp = spectrum (render (in, p), 20000);
            h2[idx++] = harmonicDb (sp, f0, 2);
        }
        check (h2[0] < -80.0, "Warmth 0: 2nd harmonic absent (dB re fundamental)", h2[0]);
        check (h2[1] > -40.0, "Warmth 100: 2nd harmonic present (dB re fundamental)", h2[1]);
    }

    // 7. Aliasing: oversampling with ADAA keeps fold-back far below 1x.
    {
        const int f0 = 701;   // 4107 Hz: its 7th harmonic and up fold back at 1x, none sits in a filter transition band
        auto in = sine (f0 * binHz, 0.5f, 1.0, 1);
        double a[5] {};
        for (int stages = 0; stages <= 4; ++stages)
        {
            Params p;
            p.driveDb = 12.0f;
            p.shape = 0.0f;
            p.lock = false;
            p.oversamplingStages = stages;
            a[stages] = aliasDb (spectrum (render (in, p), 20000), f0);
            std::printf ("      hard clip +12 dB at 4.1 kHz, %2dx: aliasing %.1f dB\n", 1 << stages, a[stages]);
        }
        check (a[2] < a[0] - 25.0, "4x vs 1x: aliasing at least 25 dB lower (dB)", a[0] - a[2]);
        check (a[4] < -80.0, "16x: aliasing below -80 dB", a[4]);
    }

    // 8. Transient / Body: with Transient 6 dB and Body 0 the hits are shaved, the bass in between untouched.
    {
        auto in = drums (3.0, 0.8f, 0.3f);   // hits reach ~1.1, bass alone 0.3 (well under the ceiling)
        Params p;
        p.ceilingDb = -1.0f;
        p.split = true;
        p.transientDb = 6.0f;
        int lat = 0;
        auto out = render (in, p, &lat);
        const int beat = (int) (fs * 0.5);
        // Hit region (first 3 ms of each beat) vs the tail (200..450 ms after the hit), beats 2..5.
        float hitIn = 0, hitOut = 0;
        double tailNull = -999;
        for (int b = 2; b < 5; ++b)
        {
            const int s = b * beat;
            hitIn = std::max (hitIn, peak (in, s, s + 150));
            hitOut = std::max (hitOut, peak (out, s + lat, s + lat + 150));
            juce::AudioBuffer<float> ib (in), ob (out);
            tailNull = std::max (tailNull, nullDb (in, out, lat, s + 9600 + lat, s + 21600 + lat));
        }
        const double shaved = juce::Decibels::gainToDecibels (hitIn) - juce::Decibels::gainToDecibels (hitOut);
        check (shaved > 6.0, "Transient 6 dB: hits come out more than 6 dB lower (dB)", shaved);
        check (tailNull < -60.0, "  the bass between the hits passes untouched (null, dB)", tailNull);

        // The opposite: Body 6 dB clips the sustained bass, the hits keep their peak at the ceiling.
        Params q;
        q.ceilingDb = -1.0f;
        q.split = true;
        q.bodyDb = 6.0f;
        auto loudBass = drums (3.0, 0.8f, 0.7f);
        auto out2 = render (loudBass, q, &lat);
        double tail2 = -999;
        for (int b = 2; b < 5; ++b)
        {
            const int s = b * beat;
            tail2 = std::max (tail2, nullDb (loudBass, out2, lat, s + 9600 + lat, s + 21600 + lat));
        }
        check (tail2 > -30.0, "Body 6 dB: the sustained bass is clipped (null, dB)", tail2);
        check (juce::Decibels::gainToDecibels (peak (out2, 4000)) <= -1.0 + 1.0e-4, "  output still within the ceiling");
    }

    // 9. Split Bands: below the knee the two bands sum back to the input level (all-pass).
    {
        auto in = drums (2.0, 0.4f, 0.2f);
        Params p;
        p.bands = true;
        p.crossoverHz = 150.0f;
        int lat = 0;
        auto out = render (in, p, &lat);
        const double d = rmsDb (out, 4000 + lat, in.getNumSamples()) - rmsDb (in, 4000, in.getNumSamples() - lat);
        check (std::abs (d) < 0.2, "Split Bands under the knee: level unchanged (dB)", d);

        // Low band raised: a loud bass under a quiet top is clipped only by the final stage, the top stays clean.
        // High band lowered by 6 dB: the top clips first (more top-band distortion than wideband).
        const int f0 = 37;
        juce::AudioBuffer<float> mixIn (1, (int) fs);
        for (int i = 0; i < mixIn.getNumSamples(); ++i)
            mixIn.setSample (0, i, 0.45f * (float) std::sin (twoPi * f0 * binHz * i / fs) + 0.45f * (float) std::sin (twoPi * 19 * f0 * binHz * i / fs));
        Params wide; wide.driveDb = 4.0f;
        Params hi = wide; hi.bands = true; hi.crossoverHz = 1000.0f; hi.lowDb = -6.0f; hi.highDb = -6.0f;
        auto sw = spectrum (render (mixIn, wide), 20000), sh = spectrum (render (mixIn, hi), 20000);
        const double imdWide = 10.0 * std::log10 (bandPower (sw, 18 * f0) + bandPower (sw, 20 * f0)) - 10.0 * std::log10 (bandPower (sw, 19 * f0));
        const double imdHi = 10.0 * std::log10 (bandPower (sh, 18 * f0) + bandPower (sh, 20 * f0)) - 10.0 * std::log10 (bandPower (sh, 19 * f0));
        check (imdHi < imdWide - 10.0, "Split Bands: the bass no longer modulates the top (intermod, dB lower)", imdWide - imdHi);
    }

    // 10. M/S: only the mid is clipped; the side passes untouched and L/R stay under the ceiling.
    {
        const int n = (int) fs * 2;
        juce::AudioBuffer<float> in (2, n);
        for (int i = 0; i < n; ++i)
        {
            const float m = 0.9f * (float) std::sin (twoPi * 200.0 * i / fs);
            const float s = 0.15f * (float) std::sin (twoPi * 3100.0 * i / fs);
            in.setSample (0, i, m + s);
            in.setSample (1, i, m - s);
        }
        Params p;
        p.driveDb = 6.0f;
        p.stereo = RazorEngine::Stereo::midSide;
        p.lock = false;
        int lat = 0;
        auto out = render (in, p, &lat);
        // Side in vs out (the side was driven by +6 dB).
        double d = 0, r = 0;
        const float gain = juce::Decibels::decibelsToGain (6.0f);
        for (int i = 4000; i < n; ++i)
        {
            const double si = gain * 0.5 * (in.getSample (0, i - lat) - in.getSample (1, i - lat));
            const double so = 0.5 * (out.getSample (0, i) - out.getSample (1, i));
            d += (so - si) * (so - si); r += si * si;
        }
        const double sideNull = 10.0 * std::log10 (d / r);
        check (sideNull < -40.0, "M/S: the side passes untouched (null, dB)", sideNull);
        check (peak (out, 4000) <= 1.06f, "M/S: left and right within the ceiling (filters only, no Lock)", peak (out, 4000));
    }

    // 11. Delta is exactly what the clipper removed; Mix 0 is the dry signal.
    {
        auto in = drums (2.0);
        Params p;
        p.driveDb = 3.0f;
        p.lock = false;
        int lat = 0;
        auto wet = render (in, p, &lat);
        p.delta = true;
        auto del = render (in, p);
        juce::AudioBuffer<float> sum (wet);
        for (int c = 0; c < 2; ++c) sum.addFrom (c, 0, del, c, 0, sum.getNumSamples());
        const double nd = nullDb (in, sum, lat, 4000, in.getNumSamples(), juce::Decibels::decibelsToGain (3.0f));
        check (nd < -50.0, "Delta + clipped = the driven input (null, dB)", nd);

        Params dry;
        dry.driveDb = 6.0f;
        dry.mix = 0.0f;
        dry.lock = false;
        auto d0 = render (in, dry);
        const double n0 = nullDb (in, d0, lat, 4000, in.getNumSamples(), juce::Decibels::decibelsToGain (6.0f));
        check (n0 < -50.0, "Mix 0: dry signal (null, dB)", n0);
    }

    // 12. Level Match takes the Drive back out (quiet signal, nothing clipped).
    {
        auto in = sine (440.0, 0.1f, 1.0);
        Params p;
        p.driveDb = 8.0f;
        p.levelMatch = true;
        int lat = 0;
        auto out = render (in, p, &lat);
        const double d = rmsDb (out, 8000, in.getNumSamples()) - rmsDb (in, 8000, in.getNumSamples());
        check (std::abs (d) < 0.05, "Level Match: same level as the input (dB)", d);
    }

    // 13. Meters: clip depth and the Clip Map history follow what happened.
    {
        RazorEngine e;
        e.prepare (fs, block, 2);
        auto in = drums (2.0);
        Params p;
        p.driveDb = 8.0f;
        run (e, in, p);
        float maxClip = 0;
        for (auto& v : e.meters.histClip) maxClip = std::max (maxClip, v.load());
        check (maxClip > 3.0f, "Clip Map records the clip depth (dB)", maxClip);
        check (e.meters.audibilityDb.load() > -60.0f && e.meters.audibilityDb.load() < 0.0f, "audibility meter reads (dB)", e.meters.audibilityDb.load());
    }

    // Immersive (7.1.4, 9.1.6): every channel under the ceiling, LFE untouched, Zone Link on the detector.
    {
        using S = juce::AudioChannelSet;
        namespace imm = rba::immersive;
        const auto layout = imm::Layout::fromChannelSet (S::create7point1point4());
        const int nch = layout.numChannels;
        int lfeCh = -1;
        for (int c = 0; c < nch; ++c) if (layout.zone[(size_t) c] == imm::lfe) lfeCh = c;
        const auto st = drums (5.0);
        juce::AudioBuffer<float> in (nch, st.getNumSamples());
        for (int c = 0; c < nch; ++c)
            for (int i = 0; i < st.getNumSamples(); ++i)
                in.setSample (c, i, (c == lfeCh ? 1.4f : 1.0f) * st.getSample (c % 2, (i + 53 * c) % st.getNumSamples()));

        auto renderImm = [&] (const juce::AudioBuffer<float>& src, const Params& p, const imm::Layout& l, int& lat)
        {
            RazorEngine e; e.setLayout (l); e.prepare (fs, 512, l.numChannels);
            lat = e.latencyFor (p);
            juce::AudioBuffer<float> out (src);
            run (e, out, p);
            return out;
        };
        Params p; p.driveDb = 12.0f; p.ceilingDb = -1.0f;
        int lat = 0;
        auto out = renderImm (in, p, layout, lat);
        float worst = 0.0f;
        for (int c = 0; c < nch; ++c)
            if (c != lfeCh) for (int i = 4800; i < out.getNumSamples(); ++i) worst = std::max (worst, std::abs (out.getSample (c, i)));
        check (juce::Decibels::gainToDecibels (worst) <= -0.999, "7.1.4 +12 dB: every channel under -1 dBFS", juce::Decibels::gainToDecibels (worst));
        float lfeDiff = 0.0f;
        for (int i = lat; i < out.getNumSamples(); ++i)
            lfeDiff = std::max (lfeDiff, std::abs (out.getSample (lfeCh, i) - in.getSample (lfeCh, i - lat)));
        check (lfeDiff == 0.0f, "7.1.4: LFE passes bit-exact, delayed by the latency", lfeDiff);

        auto q = p; q.processLfe = true;
        auto o2 = renderImm (in, q, layout, lat);
        float lfePk = 0.0f;
        for (int i = 4800; i < o2.getNumSamples(); ++i) lfePk = std::max (lfePk, std::abs (o2.getSample (lfeCh, i)));
        check (juce::Decibels::gainToDecibels (lfePk) <= -0.999, "Process LFE: LFE under -1 dBFS too", juce::Decibels::gainToDecibels (lfePk));

        // Zone Link on Transient/Body: hits only in the tops; a steady tone in front just under the ceiling.
        auto linkTest = [&] (float link)
        {
            juce::AudioBuffer<float> b (nch, (int) (3.0 * fs));
            const auto hits = drums (3.0, 0.9f, 0.0f);
            for (int c = 0; c < nch; ++c)
                for (int i = 0; i < b.getNumSamples(); ++i)
                {
                    float v = 0.0f;
                    if (layout.zone[(size_t) c] == imm::top) v = 2.2f * hits.getSample (0, i);
                    else if (layout.zone[(size_t) c] == imm::front) v = 0.6f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 300.0 * i / fs);
                    b.setSample (c, i, v);
                }
            Params r; r.split = true; r.transientDb = 6.0f; r.bodyDb = 0.0f; r.zoneLink = link;
            int l = 0;
            auto o = renderImm (b, r, layout, l);
            double e = 0.0, ref = 0.0;
            for (int i = 9600; i < b.getNumSamples() - l; ++i)
            {
                const double d = o.getSample (layout.left, i + l) - b.getSample (layout.left, i);
                e += d * d; ref += (double) b.getSample (layout.left, i) * b.getSample (layout.left, i);
            }
            return 10.0 * std::log10 (e / ref + 1e-20);
        };
        const double linked = linkTest (1.0f), free = linkTest (0.0f);
        check (linked > free + 20.0, "Zone Link 100%: front shaped by the tops' hits (error dB)", linked);
        check (free < -60.0, "Zone Link 0%: front untouched by the tops' hits (error dB)", free);

        // 9.1.6 at 4x with everything on: finite, under the ceiling, CPU.
        {
            const auto big = imm::Layout::fromChannelSet (S::create9point1point6());
            juce::AudioBuffer<float> b (big.numChannels, (int) (10.0 * fs));
            const auto d = drums (10.0);
            int bigLfe = -1;
            for (int c = 0; c < big.numChannels; ++c) { b.copyFrom (c, 0, d, c % 2, 0, d.getNumSamples()); if (big.zone[(size_t) c] == imm::lfe) bigLfe = c; }
            Params r; r.driveDb = 12.0f; r.ceilingDb = -1.0f; r.split = true; r.transientDb = 3.0f; r.bands = true; r.warmth = 0.4f; r.zoneLink = 0.5f;
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            int l = 0;
            auto o = renderImm (b, r, big, l);
            const double secs = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
            o.clear (bigLfe, 0, o.getNumSamples());
            check (juce::Decibels::gainToDecibels (peak (o, 4800)) <= -0.999, "9.1.6 bands + split + warmth: under -1 dBFS", juce::Decibels::gainToDecibels (peak (o, 4800)));
            check (secs < 10.0, "9.1.6 at 4x runs faster than real time (CPU % of one core)", 100.0 * secs / 10.0);
        }
    }

    std::printf ("\n%s (%d failure%s)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
