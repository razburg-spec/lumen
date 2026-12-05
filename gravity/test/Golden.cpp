// Writes (or checks) a bit-exact fingerprint of the stereo engine output for a set of settings.
// Used to prove that the multichannel work leaves mono and stereo exactly as they were:
//   GravityGolden write golden.bin   (with the old engine)
//   GravityGolden check golden.bin   (with the new engine) -> exit 0 when every sample matches
#include "../Source/dsp/GravityEngine.h"
#include <cstdio>
#include <random>

namespace
{
    constexpr double fs = 48000.0;
    const double twoPi = 2.0 * juce::MathConstants<double>::pi;

    juce::AudioBuffer<float> music (int channels, double seconds)
    {
        const int n = (int) (seconds * fs);
        juce::AudioBuffer<float> b (channels, n);
        std::mt19937 rng (7);
        std::normal_distribution<float> noise (0.0f, 1.0f);
        const int beat = (int) (fs * 0.5);
        for (int i = 0; i < n; ++i)
        {
            const int t = i % beat;
            const float env = std::exp (-(float) t / (float) (fs * 0.08));
            const float kick = 0.9f * env * (float) std::sin (twoPi * (48.0 + 60.0 * std::exp (-t / (fs * 0.02))) * t / fs);
            for (int c = 0; c < channels; ++c)
                b.setSample (c, i, kick + 0.2f * (float) std::sin (twoPi * (82.4 + 3 * c) * i / fs) + 0.15f * noise (rng));
        }
        return b;
    }

    std::vector<GravityEngine::Params> settings()
    {
        std::vector<GravityEngine::Params> v;
        GravityEngine::Params p;
        v.push_back (p);   // defaults: bypass-identical
        p.thresholdDb = -18.0f; p.ratio = 4.0f; p.attackMs = 10.0f; p.releaseMs = 150.0f;
        for (int m = 0; m < GravityModes::numModes; ++m) { auto q = p; q.mode = m; v.push_back (q); }
        auto q = p; q.topology = GravityEngine::Topology::feedback; q.detector = 0.8f; v.push_back (q);
        q = p; q.releaseMode = GravityEngine::ReleaseMode::automatic; q.scHpfHz = 120.0f; v.push_back (q);
        q = p; q.releaseMode = GravityEngine::ReleaseMode::sync; q.color = 0.6f; q.oversampling = 2; v.push_back (q);
        q = p; q.color = 0.4f; q.oversampling = 0; q.mix = 0.6f; q.makeupDb = 3.0f; v.push_back (q);
        q = p; q.mode = GravityModes::variMu; q.autoGain = true; q.color = 0.3f; q.oversampling = 1; v.push_back (q);
        q = p; q.externalKey = true; q.scHpfHz = 80.0f; v.push_back (q);
        return v;
    }
}

int main (int argc, char** argv)
{
    if (argc < 3) { std::printf ("usage: GravityGolden write|check file\n"); return 2; }
    const bool write = juce::String (argv[1]) == "write";
    std::vector<float> out;
    for (int channels : { 2, 1 })
        for (auto& p : settings())
        {
            GravityEngine e;
            e.prepare (fs, 512, channels);
            auto buf = music (channels, 3.0);
            auto key = music (2, 3.0);
            key.applyGain (0.5f);
            for (int s = 0; s < buf.getNumSamples(); s += 512)
            {
                juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), channels, s, juce::jmin (512, buf.getNumSamples() - s));
                juce::AudioBuffer<float> keyView (key.getArrayOfWritePointers(), 2, s, view.getNumSamples());
                e.process (view, p.externalKey ? &keyView : nullptr, p);
            }
            for (int c = 0; c < channels; ++c)
                out.insert (out.end(), buf.getReadPointer (c), buf.getReadPointer (c) + buf.getNumSamples());
        }

    juce::File f (juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]));
    if (write)
    {
        f.replaceWithData (out.data(), out.size() * sizeof (float));
        std::printf ("wrote %zu samples\n", out.size());
        return 0;
    }
    juce::MemoryBlock mb;
    f.loadFileAsData (mb);
    if (mb.getSize() != out.size() * sizeof (float)) { std::printf ("FAIL size differs\n"); return 1; }
    const float* ref = (const float*) mb.getData();
    size_t diff = 0;
    for (size_t i = 0; i < out.size(); ++i)
        if (std::memcmp (&ref[i], &out[i], sizeof (float)) != 0) ++diff;
    std::printf ("%s  %zu of %zu samples differ\n", diff == 0 ? "PASS" : "FAIL", diff, out.size());
    return diff == 0 ? 0 : 1;
}
