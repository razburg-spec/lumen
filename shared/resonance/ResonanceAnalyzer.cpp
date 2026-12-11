#include "ResonanceAnalyzer.h"
#include <algorithm>
#include <cmath>

namespace rba::resonance
{

//==============================================================================
void LearnMap::setNodes (const std::vector<Node>& in)
{
    const juce::SpinLock::ScopedLockType sl (lock);
    count = juce::jmin ((int) in.size(), maxNodes);
    for (int i = 0; i < count; ++i)
        nodes[(size_t) i] = in[(size_t) i];
    ++rev;
}

std::vector<Node> LearnMap::getNodes() const
{
    const juce::SpinLock::ScopedLockType sl (lock);
    return { nodes.begin(), nodes.begin() + count };
}

int LearnMap::numActive() const
{
    const juce::SpinLock::ScopedLockType sl (lock);
    int n = 0;
    for (int i = 0; i < count; ++i)
        n += nodes[(size_t) i].enabled ? 1 : 0;
    return n;
}

void LearnMap::snapshot (std::array<Node, maxNodes>& out, int& outCount) const
{
    const juce::SpinLock::ScopedTryLockType sl (lock);
    if (! sl.isLocked())
        return;
    out = nodes;
    outCount = count;
}

//==============================================================================
float Analyzer::softCut (float e)
{
    constexpr float thr = 1.0f, knee = 2.0f;
    if (e < thr - knee * 0.5f) return 0.0f;
    if (e > thr + knee * 0.5f) return e - thr;
    const float x = e - thr + knee * 0.5f;
    return x * x / (2.0f * knee);
}

void Analyzer::prepare (double sampleRate, int fftSize, int hop)
{
    sr = sampleRate;
    fft = fftSize;
    hopSize = hop;
    bins = fft / 2 + 1;
    hzPerBin = (float) (sr / fft);
    framesPerSecond = (float) (sr / hopSize);

    for (auto* v : { &db, &prevDb, &pk, &contour, &env, &excess, &weight, &target, &smooth, &applied, &fixedExcess, &fixedCut })
        v->assign ((size_t) bins, 0.0f);
    freqs.resize ((size_t) bins);
    for (int k = 0; k < bins; ++k)
        freqs[(size_t) k] = (float) k * hzPerBin;

    // log grid from 20 Hz to Nyquist
    gridStartLog2 = std::log2 (20.0f);
    const float endLog2 = std::log2 ((float) (sr * 0.5));
    const int g = (int) std::ceil ((endLog2 - gridStartLog2) / gridStep) + 1;
    gridIn.assign ((size_t) g, 0.0f);
    gridOut.assign ((size_t) g, 0.0f);
    prefix.assign ((size_t) g + 1, 0.0f);
    gridToBinLo.resize ((size_t) g);  gridToBinFrac.resize ((size_t) g);
    for (int i = 0; i < g; ++i)
    {
        const float f = std::exp2 (gridStartLog2 + (float) i * gridStep);
        const float pos = juce::jlimit (0.0f, (float) (bins - 1) - 1.0e-3f, f / hzPerBin);
        gridToBinLo[(size_t) i] = (int) pos;
        gridToBinFrac[(size_t) i] = pos - (float) (int) pos;
    }
    binToGridLo.resize ((size_t) bins);  binToGridFrac.resize ((size_t) bins);
    for (int k = 0; k < bins; ++k)
    {
        const float f = juce::jmax (20.0f, freqs[(size_t) k]);
        const float pos = juce::jlimit (0.0f, (float) (g - 1) - 1.0e-3f, (std::log2 (f) - gridStartLog2) / gridStep);
        binToGridLo[(size_t) k] = (int) pos;
        binToGridFrac[(size_t) k] = pos - (float) (int) pos;
    }

    learnAcc.assign ((size_t) bins, 0.0);
    weightsValid = false;
    nodeRev = 0xffffffff;
    reset();
}

void Analyzer::reset()
{
    std::fill (smooth.begin(), smooth.end(), 0.0f);
    std::fill (applied.begin(), applied.end(), 0.0f);
    std::fill (prevDb.begin(), prevDb.end(), -120.0f);
    runningMaxDb = -120.0f;
    fluxMean = 0.0f; fluxVar = 1.0f; holdFrames = 0;
    slowLoss = 0.0f;
}

void Analyzer::logSmooth (const float* in, float* out, float widthOct)
{
    const int g = (int) gridIn.size();
    for (int i = 0; i < g; ++i)
    {
        const int lo = gridToBinLo[(size_t) i];
        const float fr = gridToBinFrac[(size_t) i];
        gridIn[(size_t) i] = in[lo] + fr * (in[lo + 1] - in[lo]);
    }

    const int w = juce::jmax (1, juce::roundToInt (widthOct / gridStep));
    auto box = [&] (const std::vector<float>& src, std::vector<float>& dst)
    {
        prefix[0] = 0.0f;
        for (int i = 0; i < g; ++i)
            prefix[(size_t) i + 1] = prefix[(size_t) i] + src[(size_t) i];
        const int left = w / 2, right = w - 1 - w / 2;
        for (int i = 0; i < g; ++i)
        {
            const int a = juce::jmax (0, i - left), b = juce::jmin (g - 1, i + right);
            dst[(size_t) i] = (prefix[(size_t) b + 1] - prefix[(size_t) a]) / (float) (b - a + 1);
        }
    };
    box (gridIn, gridOut);
    box (gridOut, gridIn);

    for (int k = 0; k < bins; ++k)
    {
        const int lo = binToGridLo[(size_t) k];
        const float fr = binToGridFrac[(size_t) k];
        out[k] = gridIn[(size_t) lo] + fr * (gridIn[(size_t) lo + 1] - gridIn[(size_t) lo]);
    }
}

void Analyzer::buildWeights (const Settings& s)
{
    const float lo = juce::jlimit (20.0f, 20000.0f, s.lowHz), hi = juce::jlimit (lo * 1.1f, 22000.0f, s.highHz);
    for (int k = 0; k < bins; ++k)
    {
        const float f = juce::jmax (1.0f, freqs[(size_t) k]);
        const float lf = std::log2 (f / 3200.0f) / 1.3f;
        const float ear = juce::jlimit (0.25f, 1.0f, std::exp (-0.5f * lf * lf));
        const float a = juce::jlimit (0.0f, 1.0f, (std::log2 (f / lo) + 0.33f) / 0.33f);
        const float b = juce::jlimit (0.0f, 1.0f, (std::log2 (hi / f) + 0.33f) / 0.33f);
        weight[(size_t) k] = ear * a * b;
    }
    weightsFor = s;
    weightsValid = true;
}

float Analyzer::estimateF0 (const float* power) const
{
    constexpr int numCands = 60;
    std::array<float, numCands> scores {}, sorted {};
    std::array<float, numCands> cands {};
    float total = 0.0f;
    for (int k = 1; k < bins; ++k)
        total += power[k];
    if (total < 1.0e-9f)
        return 0.0f;

    for (int c = 0; c < numCands; ++c)
    {
        const float f0 = 70.0f * std::pow (1000.0f / 70.0f, (float) c / (float) (numCands - 1));
        cands[(size_t) c] = f0;
        float s = 0.0f; int n = 0;
        for (int h = 1; h <= 8; ++h)
        {
            const int k = juce::roundToInt (f0 * (float) h / hzPerBin);
            if (k + 1 >= bins) break;
            s += std::sqrt (juce::jmax (power[k - 1], power[k], power[k + 1]));
            ++n;
        }
        scores[(size_t) c] = n > 0 ? s / std::sqrt ((float) n) : 0.0f;
    }
    sorted = scores;
    std::nth_element (sorted.begin(), sorted.begin() + numCands / 2, sorted.end());
    const auto best = (int) (std::max_element (scores.begin(), scores.end()) - scores.begin());
    return scores[(size_t) best] > 3.0f * sorted[(size_t) numCands / 2] ? cands[(size_t) best] : 0.0f;
}

void Analyzer::process (const float* power, float levelDb, const Settings& s, const LearnMap& map, float* gainDb)
{
    for (int k = 0; k < bins; ++k)
        db[(size_t) k] = 10.0f * std::log10 (power[k] + 1.0e-12f);

    // 1. peak-hold contour
    const int half = juce::jmax (1, juce::roundToInt (175.0f / hzPerBin));
    for (int k = 0; k < bins; ++k)
    {
        float m = db[(size_t) k];
        for (int j = juce::jmax (0, k - half), e = juce::jmin (bins - 1, k + half); j <= e; ++j)
            m = juce::jmax (m, db[(size_t) j]);
        pk[(size_t) k] = m;
    }
    logSmooth (pk.data(), contour.data(), 1.0f / 12.0f);

    // 2-3. envelope and excess
    const float width = 1.0f / 3.0f + juce::jlimit (0.0f, 1.0f, s.focus) * (1.5f - 1.0f / 3.0f);
    logSmooth (contour.data(), env.data(), width);
    for (int k = 0; k < bins; ++k)
        excess[(size_t) k] = juce::jmax (0.0f, contour[(size_t) k] - env[(size_t) k]);

    if (! weightsValid || ! juce::exactlyEqual (weightsFor.lowHz, s.lowHz) || ! juce::exactlyEqual (weightsFor.highHz, s.highHz))
        buildWeights (s);

    // gate: ignore silence and the quiet tails between phrases
    runningMaxDb = juce::jmax (levelDb, runningMaxDb - 1.0f / framesPerSecond);
    const bool active = levelDb > -70.0f && levelDb > runningMaxDb - 50.0f;

    if (learning && active)
    {
        for (int k = 0; k < bins; ++k)
            learnAcc[(size_t) k] += juce::jmin (18.0f, excess[(size_t) k]);
        ++learnCount;
    }

    // 4. Fixed layer from the learned nodes
    if (map.revision() != nodeRev)
    {
        const auto r = map.revision();
        map.snapshot (nodeCopy, nodeCount);
        nodeRev = r;
        std::fill (fixedExcess.begin(), fixedExcess.end(), 0.0f);
        std::fill (fixedCut.begin(), fixedCut.end(), 0.0f);
        for (int n = 0; n < nodeCount; ++n)
        {
            const auto& node = nodeCopy[(size_t) n];
            if (! node.enabled)
                continue;
            const float sigma = juce::jmax (1.0f / 48.0f, node.widthOct / 2.355f);
            for (int k = 1; k < bins; ++k)
            {
                const float d = std::log2 (freqs[(size_t) k] / node.hz) / sigma;
                if (std::abs (d) > 4.0f) continue;
                const float shape = std::exp (-0.5f * d * d);
                fixedExcess[(size_t) k] = juce::jmax (fixedExcess[(size_t) k], node.excessDb * shape);
                fixedCut[(size_t) k] = juce::jmax (fixedCut[(size_t) k], node.cutDb * shape);
            }
        }
    }

    const float b = juce::jlimit (0.0f, 1.0f, s.balance);
    const float wf = juce::jmin (1.0f, 2.0f * b), wm = juce::jmin (1.0f, 2.0f * (1.0f - b));
    const float depth = juce::jlimit (0.0f, 24.0f, s.depthDb), scale = depth / 6.0f;
    for (int k = 0; k < bins; ++k)
    {
        if (! active) { target[(size_t) k] = 0.0f; continue; }
        const float moving = softCut (juce::jmax (0.0f, excess[(size_t) k] - fixedExcess[(size_t) k]));
        const float t = (wf * fixedCut[(size_t) k] + wm * moving) * weight[(size_t) k] * scale;
        target[(size_t) k] = juce::jmin (t, depth);
    }

    // 5. protections
    if (s.toneProtect && active)
        if (const float f0 = estimateF0 (power); f0 > 0.0f)
            for (int h = 1; h <= 6; ++h)
            {
                const float c = f0 * (float) h / hzPerBin;
                for (int k = juce::jmax (0, (int) std::ceil (c - 1.5f)), e = juce::jmin (bins - 1, (int) (c + 1.5f)); k <= e; ++k)
                    target[(size_t) k] *= 0.5f;
            }

    {
        float flux = 0.0f; int n = 0;
        for (int k = 1; k < bins; ++k)
            if (weight[(size_t) k] > 0.3f)
            {
                flux += juce::jmax (0.0f, db[(size_t) k] - prevDb[(size_t) k]);
                ++n;
            }
        flux = n > 0 ? flux / (float) n : 0.0f;
        const bool onset = active && flux > 1.5f && flux > fluxMean + 3.0f * std::sqrt (fluxVar);
        const float a = 0.05f, d = flux - fluxMean;
        fluxMean += a * d;
        fluxVar = (1.0f - a) * (fluxVar + a * d * d);
        if (onset && s.transientProtect)
            holdFrames = (int) std::ceil (0.03f * framesPerSecond) + 1;
        if (holdFrames > 0)
        {
            --holdFrames;
            if (s.transientProtect)
                for (auto& t : target) t *= 0.3f;
        }
    }
    std::copy (db.begin(), db.end(), prevDb.begin());

    // Speed: per-bin attack / release
    const float sp = juce::jlimit (0.0f, 1.0f, s.speed);
    const float atkMs = 5.0f + sp * 25.0f, relMs = 40.0f + sp * 260.0f;
    const float ca = std::exp (-1000.0f / (atkMs * framesPerSecond)), cr = std::exp (-1000.0f / (relMs * framesPerSecond));
    for (int k = 0; k < bins; ++k)
    {
        const float t = target[(size_t) k], prev = smooth[(size_t) k];
        const float c = t > prev ? ca : cr;
        smooth[(size_t) k] = c * prev + (1.0f - c) * t;
    }
    logSmooth (smooth.data(), applied.data(), 1.0f / 12.0f);

    // 6. Brightness Keep
    float loss = 0.0f; int n = 0;
    for (int k = 0; k < bins; ++k)
        if (freqs[(size_t) k] > 2500.0f) { loss += applied[(size_t) k]; ++n; }
    loss = n > 0 ? loss / (float) n : 0.0f;
    const float cs = std::exp (-1.0f / framesPerSecond);
    slowLoss = cs * slowLoss + (1.0f - cs) * loss;

    for (int k = 0; k < bins; ++k)
    {
        float comp = 0.0f;
        if (s.brightnessKeep)
        {
            const float shelf = juce::jlimit (0.0f, 1.0f, (std::log2 (juce::jmax (1.0f, freqs[(size_t) k]) / 2500.0f) + 1.0f) * 0.5f);
            comp = 0.3f * shelf * slowLoss;
        }
        gainDb[k] = -applied[(size_t) k] + comp;
    }
}

//==============================================================================
void Analyzer::startLearn()
{
    std::fill (learnAcc.begin(), learnAcc.end(), 0.0);
    learnCount = 0;
    learning = true;
}

void Analyzer::absorbLearn (const Analyzer& other)
{
    if (other.learnAcc.size() != learnAcc.size())
        return;
    for (size_t k = 0; k < learnAcc.size(); ++k)
        learnAcc[k] += other.learnAcc[k];
    learnCount += other.learnCount;
}

std::vector<Node> Analyzer::finishLearn (const std::vector<Node>& previous, const Settings& s)
{
    learning = false;

    std::vector<Node> out;
    for (const auto& p : previous)
        if (p.locked && (int) out.size() < LearnMap::maxNodes)
            out.push_back (p);
    if (learnCount <= 0)
        return out;

    buildWeights (s);
    std::vector<float> mean ((size_t) bins), sm ((size_t) bins);
    for (int k = 0; k < bins; ++k)
        mean[(size_t) k] = (float) (learnAcc[(size_t) k] / (double) learnCount);
    logSmooth (mean.data(), sm.data(), 1.0f / 24.0f);

    struct Peak { int bin; float score; };
    std::vector<Peak> peaks;
    for (int k = 2; k < bins - 2; ++k)
    {
        const float v = sm[(size_t) k] * weight[(size_t) k];
        if (v > 1.0f && sm[(size_t) k] >= sm[(size_t) k - 1] && sm[(size_t) k] >= sm[(size_t) k + 1]
            && sm[(size_t) k] >= sm[(size_t) k - 2] && sm[(size_t) k] >= sm[(size_t) k + 2])
            peaks.push_back ({ k, v });
    }
    std::sort (peaks.begin(), peaks.end(), [] (auto& a, auto& b) { return a.score > b.score; });

    auto tooClose = [&] (float hz)
    {
        for (auto& n : out)
            if (std::abs (std::log2 (hz / n.hz)) < 1.0f / 6.0f)
                return true;
        return false;
    };

    for (const auto& p : peaks)
    {
        if ((int) out.size() >= LearnMap::maxNodes)
            break;
        const float hz = freqs[(size_t) p.bin];
        if (tooClose (hz))
            continue;
        const float peak = sm[(size_t) p.bin], halfLevel = peak * 0.5f;
        int l = p.bin, r = p.bin;
        while (l > 1 && sm[(size_t) l] > halfLevel) --l;
        while (r < bins - 1 && sm[(size_t) r] > halfLevel) ++r;
        const float widthOct = juce::jlimit (1.0f / 12.0f, 1.0f, std::log2 (juce::jmax (freqs[(size_t) r], 1.0f) / juce::jmax (freqs[(size_t) l], 1.0f)));

        Node n;
        n.hz = hz;
        n.excessDb = peak;
        n.cutDb = juce::jlimit (0.0f, 12.0f, softCut (peak));
        n.widthOct = widthOct;
        out.push_back (n);
    }
    std::sort (out.begin(), out.end(), [] (auto& a, auto& b) { return a.hz < b.hz; });
    return out;
}

} // namespace rba::resonance
