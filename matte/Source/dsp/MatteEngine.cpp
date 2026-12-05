#include "MatteEngine.h"
#include <cmath>

using rba::resonance::Analyzer;

void MatteEngine::prepare (double sampleRate, int maxBlockSize, int numChannels)
{
    sr = sampleRate;
    numChans = juce::jlimit (1, 2, numChannels);
    ratio = juce::jlimit (1, 4, (int) std::round (sr / 48000.0));
    if (ratio == 3) ratio = 4;
    fftSize = 2048 * ratio;
    hop = fftSize / 4;
    bins = fftSize / 2 + 1;
    irNatural = 1024 * ratio;
    irLinear = fftSize;

    const int order = (int) std::round (std::log2 ((double) fftSize));
    anaFft = std::make_unique<juce::dsp::FFT> (order);
    irFft = std::make_unique<juce::dsp::FFT> (order + 1);

    window.resize ((size_t) fftSize);
    for (int n = 0; n < fftSize; ++n)
        window[(size_t) n] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * ((float) n + 0.5f) / (float) fftSize);
    fftWork.assign ((size_t) fftSize * 2, 0.0f);
    powerTmp.assign ((size_t) bins, 0.0f);
    cplxA.assign ((size_t) fftSize * 2, {});
    cplxB.assign ((size_t) fftSize * 2, {});
    irWork.assign ((size_t) fftSize * 2, 0.0f);

    for (auto& r : ring)
        r.assign ((size_t) fftSize, 0.0f);

    for (auto& d : det)
    {
        d.analyzer.prepare (sr, fftSize, hop);
        d.power.assign ((size_t) bins, 0.0f);
        d.gainDb.assign ((size_t) bins, 0.0f);
        d.lastBuiltDb.assign ((size_t) bins, 1000.0f);
        d.natural.prepare (irNatural, 2);
        d.linear.prepare (irLinear, 2);
        // Start as a clean pass-through (a unit impulse), so audio flows before the first analysis.
        std::fill (irWork.begin(), irWork.end(), 0.0f);
        irWork[0] = 1.0f;
        d.natural.setImpulse (irWork.data(), irNatural);
        std::fill (irWork.begin(), irWork.end(), 0.0f);
        irWork[(size_t) irLinear / 2] = 1.0f;
        d.linear.setImpulse (irWork.data(), irLinear);
        d.needsBuild = true;
    }

    dryLength = LinearConvolver::blockSize + irLinear / 2 + maxBlockSize + 8;
    dryDelay.setSize (2, dryLength);
    scratch.setSize (2, juce::jmax (1, maxBlockSize));

    makeupSmooth.reset (sr, 0.05);
    outputSmooth.reset (sr, 0.03);
    mixSmooth.reset (sr, 0.03);

    spectrumSmoothDb.assign ((size_t) bins, -120.0f);
    for (int i = 0; i < displayPoints; ++i)
    {
        const float pos = juce::jlimit (0.0f, (float) (bins - 1) - 1.0e-3f, displayHz (i) / (float) (sr / fftSize));
        dispLo[(size_t) i] = (int) pos;
        dispFrac[(size_t) i] = pos - (float) (int) pos;
    }
    reset();
}

void MatteEngine::reset()
{
    for (auto& r : ring)
        std::fill (r.begin(), r.end(), 0.0f);
    ringPos = hopCounter = 0;
    for (auto& d : det)
    {
        d.analyzer.reset();
        std::fill (d.gainDb.begin(), d.gainDb.end(), 0.0f);
        std::fill (d.lastBuiltDb.begin(), d.lastBuiltDb.end(), 1000.0f);
        d.natural.reset();
        d.linear.reset();
        for (auto& b : d.bells)
            b = Bell {};
        d.needsBuild = true;
    }
    dryDelay.clear();
    dryPos = 0;
    makeupTargetDb = makeupDb = 0.0f;
    makeupSmooth.setCurrentAndTargetValue (1.0f);
    outputSmooth.setCurrentAndTargetValue (1.0f);
    mixSmooth.setCurrentAndTargetValue (1.0f);
}

int MatteEngine::latencyFor (const Params& p) const
{
    switch (p.phase)
    {
        case Phase::live:    return 0;
        case Phase::natural: return LinearConvolver::blockSize;
        case Phase::linear:  return LinearConvolver::blockSize + irLinear / 2;
    }
    return 0;
}

//==============================================================================
void MatteEngine::analyse (int ringIndex, std::vector<float>& power, float& levelDb)
{
    const auto& r = ring[(size_t) ringIndex];
    double sum = 0.0;
    for (int n = 0; n < fftSize; ++n)
    {
        const float x = r[(size_t) ((ringPos + n) % fftSize)];
        sum += (double) x * x;
        fftWork[(size_t) n] = x * window[(size_t) n];
    }
    std::fill (fftWork.begin() + fftSize, fftWork.end(), 0.0f);
    levelDb = 10.0f * (float) std::log10 (sum / fftSize + 1.0e-20);
    anaFft->performRealOnlyForwardTransform (fftWork.data(), true);
    for (int k = 0; k < bins; ++k)
    {
        const float re = fftWork[(size_t) (2 * k)], im = fftWork[(size_t) (2 * k + 1)];
        power[(size_t) k] = re * re + im * im;
    }
}

void MatteEngine::buildMinimumPhase (const std::vector<float>& gainDb, std::vector<float>& ir)
{
    // Real cepstrum of the log magnitude, folded to make it causal, back to a minimum-phase spectrum.
    const int M = fftSize * 2;
    const float toLn = std::log (10.0f) / 20.0f;
    for (int i = 0; i <= M / 2; ++i)
    {
        const float pos = (float) i * 0.5f;
        const int lo = juce::jmin ((int) pos, bins - 2);
        const float fr = pos - (float) lo;
        const float g = gainDb[(size_t) lo] + fr * (gainDb[(size_t) lo + 1] - gainDb[(size_t) lo]);
        cplxA[(size_t) i] = { g * toLn, 0.0f };
        if (i > 0 && i < M / 2)
            cplxA[(size_t) (M - i)] = cplxA[(size_t) i];
    }
    irFft->perform (cplxA.data(), cplxB.data(), true);   // cepstrum (real)

    cplxA[0] = { cplxB[0].real(), 0.0f };
    for (int n = 1; n < M / 2; ++n)
        cplxA[(size_t) n] = { 2.0f * cplxB[(size_t) n].real(), 0.0f };
    cplxA[(size_t) M / 2] = { cplxB[(size_t) M / 2].real(), 0.0f };
    for (int n = M / 2 + 1; n < M; ++n)
        cplxA[(size_t) n] = {};

    irFft->perform (cplxA.data(), cplxB.data(), false);
    for (int i = 0; i < M; ++i)
        cplxA[(size_t) i] = std::exp (cplxB[(size_t) i]);
    irFft->perform (cplxA.data(), cplxB.data(), true);

    const int fadeStart = irNatural * 3 / 4;
    for (int n = 0; n < irNatural; ++n)
    {
        float w = 1.0f;
        if (n >= fadeStart)
            w = 0.5f + 0.5f * std::cos (juce::MathConstants<float>::pi * (float) (n - fadeStart) / (float) (irNatural - fadeStart));
        ir[(size_t) n] = cplxB[(size_t) n].real() * w;
    }
}

void MatteEngine::buildLinearPhase (const std::vector<float>& gainDb, std::vector<float>& ir)
{
    const int M = fftSize * 2;
    for (int i = 0; i <= M / 2; ++i)
    {
        const float pos = (float) i * 0.5f;
        const int lo = juce::jmin ((int) pos, bins - 2);
        const float fr = pos - (float) lo;
        const float g = gainDb[(size_t) lo] + fr * (gainDb[(size_t) lo + 1] - gainDb[(size_t) lo]);
        cplxA[(size_t) i] = { juce::Decibels::decibelsToGain (g, -200.0f), 0.0f };
        if (i > 0 && i < M / 2)
            cplxA[(size_t) (M - i)] = cplxA[(size_t) i];
    }
    irFft->perform (cplxA.data(), cplxB.data(), true);   // zero-phase response, centred on 0

    const int L = irLinear;
    for (int n = 0; n < L; ++n)
    {
        const int src = (n - L / 2 + M) % M;
        const float w = 0.5f + 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) (n - L / 2) / (float) L);
        ir[(size_t) n] = cplxB[(size_t) src].real() * w;
    }
}

//==============================================================================
void MatteEngine::updateBells (DetectChannel& d, const Params&)
{
    // Candidate cuts: local maxima of the reduction, deepest first, at least 1/6 octave apart.
    struct Cand { int bin; float cut; };
    std::array<Cand, maxBells> cands {};
    int numCands = 0;
    const float hzPerBin = (float) (sr / fftSize);
    const auto& g = d.gainDb;

    for (int pass = 0; pass < maxBells; ++pass)
    {
        int best = -1; float bestCut = 0.3f;
        for (int k = 2; k < bins - 2; ++k)
        {
            const float c = -g[(size_t) k];
            if (c <= bestCut || c < -g[(size_t) k - 1] || c < -g[(size_t) k + 1])
                continue;
            bool taken = false;
            for (int j = 0; j < numCands && ! taken; ++j)
                taken = std::abs (std::log2 (((float) k + 0.5f) / ((float) cands[(size_t) j].bin + 0.5f))) < 1.0f / 6.0f;
            if (! taken) { best = k; bestCut = c; }
        }
        if (best < 0) break;
        cands[(size_t) numCands++] = { best, bestCut };
    }

    std::array<bool, maxBells> used {};
    for (int c = 0; c < numCands; ++c)
    {
        const int k = cands[(size_t) c].bin;
        const float cut = cands[(size_t) c].cut, half = cut * 0.5f;
        int l = k, r = k;
        while (l > 1 && -g[(size_t) l] > half) --l;
        while (r < bins - 1 && -g[(size_t) r] > half) ++r;
        const float fc = juce::jmax (20.0f, (float) k * hzPerBin);
        const float bw = juce::jmax (hzPerBin, (float) (r - l) * hzPerBin);
        const float q = juce::jlimit (0.5f, 12.0f, fc / bw);

        int slot = -1; float bestDist = 1.0f / 3.0f;
        for (int b = 0; b < maxBells; ++b)
            if (! used[(size_t) b] && d.bells[(size_t) b].active)
            {
                const float dist = std::abs (std::log2 (fc / d.bells[(size_t) b].fc));
                if (dist < bestDist) { bestDist = dist; slot = b; }
            }
        if (slot < 0)
            for (int b = 0; b < maxBells && slot < 0; ++b)
                if (! used[(size_t) b] && ! d.bells[(size_t) b].active)
                    slot = b;
        if (slot < 0)
            continue;

        auto& bell = d.bells[(size_t) slot];
        if (! bell.active)
        {
            bell.fc = fc; bell.q = q; bell.db = 0.0f;
            bell.ic1 = {}; bell.ic2 = {};
        }
        bell.active = true;
        bell.tFc = fc; bell.tQ = q; bell.tDb = -cut * 0.85f;   // bells overlap a little; keep the sum near the curve
        used[(size_t) slot] = true;
    }
    for (int b = 0; b < maxBells; ++b)
        if (! used[(size_t) b])
            d.bells[(size_t) b].tDb = 0.0f;
}

void MatteEngine::processBells (DetectChannel& d, float* const* data, int numData, int numSamples)
{
    constexpr int sub = 16;
    const float c = std::exp (-(float) sub / (0.015f * (float) sr));
    for (int start = 0; start < numSamples; start += sub)
    {
        const int n = juce::jmin (sub, numSamples - start);
        for (auto& b : d.bells)
        {
            if (! b.active)
                continue;
            b.fc = std::exp2 (c * std::log2 (b.fc) + (1.0f - c) * std::log2 (b.tFc));
            b.q = c * b.q + (1.0f - c) * b.tQ;
            b.db = c * b.db + (1.0f - c) * b.tDb;
            if (std::abs (b.tDb) < 1.0e-6f && std::abs (b.db) < 0.02f)
            {
                b.active = false;
                continue;
            }
            const float A = std::pow (10.0f, b.db / 40.0f);
            const float gg = std::tan (juce::MathConstants<float>::pi * juce::jmin (b.fc, (float) sr * 0.45f) / (float) sr);
            b.k = 1.0f / (b.q * A);
            b.a1 = 1.0f / (1.0f + gg * (gg + b.k));
            b.a2 = gg * b.a1;
            b.a3 = gg * b.a2;
            b.amp = b.k * (A * A - 1.0f);

            for (int ch = 0; ch < numData; ++ch)
            {
                auto* x = data[ch] + start;
                float ic1 = b.ic1[(size_t) ch], ic2 = b.ic2[(size_t) ch];
                for (int i = 0; i < n; ++i)
                {
                    const float v0 = x[i];
                    const float v3 = v0 - ic2;
                    const float v1 = b.a1 * ic1 + b.a2 * v3;
                    const float v2 = ic2 + b.a2 * ic1 + b.a3 * v3;
                    ic1 = 2.0f * v1 - ic1;
                    ic2 = 2.0f * v2 - ic2;
                    x[i] = v0 + b.amp * v1;
                }
                b.ic1[(size_t) ch] = ic1;
                b.ic2[(size_t) ch] = ic2;
            }
        }
    }
}

//==============================================================================
void MatteEngine::startLearn (float seconds)
{
    learnSecondsWanted = juce::jmax (0.0f, seconds);
    learnStopRequested = false;
    learnProgressValue = 0.0f;
    learnedSecondsValue = 0.0f;
    learnState = learnRequested;
}

void MatteEngine::stopLearn()
{
    if (isLearning())
        learnStopRequested = true;
}

bool MatteEngine::finishPendingLearn (const rba::resonance::Settings& s)
{
    if (learnState.load() != learnFinishing)
        return false;
    auto& a = det[0].analyzer;
    if (learnDual)
        a.absorbLearn (det[1].analyzer);
    map.setNodes (a.finishLearn (map.getNodes(), s));
    learnState = learnIdle;
    return true;
}

void MatteEngine::runHop (const Params& p, int numDetect)
{
    // Learn control
    if (learnState.load() == learnRequested)
    {
        for (auto& d : det)
            d.analyzer.startLearn();
        learnDual = numDetect > 1;
        learnState = learnRunning;
    }

    // Analysis
    float level0 = -120.0f, level1 = -120.0f;
    if (activeStereo == Stereo::link || numChans == 1)
    {
        analyse (0, det[0].power, level0);
        if (numChans > 1)
        {
            analyse (1, powerTmp, level1);
            for (int k = 0; k < bins; ++k)
                det[0].power[(size_t) k] = 0.5f * (det[0].power[(size_t) k] + powerTmp[(size_t) k]);
            level0 = juce::jmax (level0, level1);
        }
    }
    else
    {
        analyse (0, det[0].power, level0);
        analyse (1, det[1].power, level1);
        // Mid/side: the side is often far quieter; gate it on the mid's level so it is still treated.
        if (activeStereo == Stereo::midSide)
            level1 = juce::jmax (level1, level0 - 20.0f);
    }

    for (int d = 0; d < numDetect; ++d)
        det[(size_t) d].analyzer.process (det[(size_t) d].power.data(), d == 0 ? level0 : level1,
                                          p.analysis, map, det[(size_t) d].gainDb.data());

    // Auto Gain: power-weighted loss of the curve, followed slowly.
    {
        double before = 0.0, after = 0.0;
        for (int k = 1; k < bins; ++k)
        {
            const double pw = det[0].power[(size_t) k];
            before += pw;
            after += pw * std::pow (10.0, det[0].gainDb[(size_t) k] / 10.0);
        }
        const float lossDb = before > 1.0e-12 ? (float) (10.0 * std::log10 (after / before)) : 0.0f;
        const float a = std::exp (-(float) hop / (1.5f * (float) sr));
        makeupTargetDb = a * makeupTargetDb + (1.0f - a) * juce::jlimit (0.0f, 12.0f, -lossDb);
    }

    // Filters
    for (int d = 0; d < numDetect; ++d)
    {
        auto& dc = det[(size_t) d];
        if (activePhase == Phase::live)
        {
            updateBells (dc, p);
            continue;
        }
        float diff = 0.0f;
        for (int k = 0; k < bins; ++k)
            diff = juce::jmax (diff, std::abs (dc.gainDb[(size_t) k] - dc.lastBuiltDb[(size_t) k]));
        if (diff < 0.02f && ! dc.needsBuild)
            continue;
        if (activePhase == Phase::natural)
        {
            buildMinimumPhase (dc.gainDb, irWork);
            dc.natural.setImpulse (irWork.data(), irNatural);
        }
        else
        {
            buildLinearPhase (dc.gainDb, irWork);
            dc.linear.setImpulse (irWork.data(), irLinear);
        }
        std::copy (dc.gainDb.begin(), dc.gainDb.end(), dc.lastBuiltDb.begin());
        dc.needsBuild = false;
    }

    // Learn progress
    if (learnState.load() == learnRunning)
    {
        const float secs = (float) det[0].analyzer.learnedFrames() * (float) hop / (float) sr;
        const float wanted = learnSecondsWanted.load();
        learnedSecondsValue = secs;
        learnProgressValue = wanted > 0.0f ? juce::jmin (1.0f, secs / wanted) : juce::jmin (1.0f, secs / 60.0f);
        if ((wanted > 0.0f && secs >= wanted) || learnStopRequested.load())
        {
            for (auto& d : det)
                d.analyzer.cancelLearn();
            learnState = learnFinishing;
        }
    }

    publishDisplay (numDetect);
}

void MatteEngine::publishDisplay (int numDetect)
{
    const float fall = 30.0f * (float) hop / (float) sr;   // dB per hop (30 dB/s)
    const float norm = 10.0f * std::log10 ((float) fftSize * (float) fftSize / 8.0f);   // ~0 dBFS for a full-scale sine
    float cutMax = 0.0f;
    for (int k = 0; k < bins; ++k)
    {
        const float v = 10.0f * std::log10 (det[0].power[(size_t) k] + 1.0e-20f) - norm;
        auto& s = spectrumSmoothDb[(size_t) k];
        s = juce::jmax (v, s - fall);
    }

    const juce::SpinLock::ScopedTryLockType sl (displayLock);
    if (! sl.isLocked())
        return;
    for (int i = 0; i < displayPoints; ++i)
    {
        const int lo = dispLo[(size_t) i];
        const float fr = dispFrac[(size_t) i];
        auto lerp = [&] (const std::vector<float>& v) { return v[(size_t) lo] + fr * (v[(size_t) lo + 1] - v[(size_t) lo]); };
        const float in = lerp (spectrumSmoothDb);
        float cut = lerp (det[0].analyzer.reductionDb());
        float gain = lerp (det[0].gainDb);
        if (numDetect > 1)
        {
            cut = juce::jmax (cut, lerp (det[1].analyzer.reductionDb()));
            gain = juce::jmin (gain, lerp (det[1].gainDb));
        }
        display.inDb[(size_t) i] = in;
        display.outDb[(size_t) i] = in + gain;
        display.cutDb[(size_t) i] = cut;
        cutMax = juce::jmax (cutMax, cut);
    }
    display.makeupDb = makeupTargetDb;
    display.maxCutDb = cutMax;
    ++display.serial;
    maxCut = cutMax;
}

bool MatteEngine::readDisplay (Display& out) const
{
    const juce::SpinLock::ScopedLockType sl (displayLock);
    if (out.serial == display.serial)
        return false;
    out = display;
    return true;
}

//==============================================================================
void MatteEngine::process (juce::AudioBuffer<float>& main, const juce::AudioBuffer<float>* sidechain, const Params& p)
{
    const int numSamples = main.getNumSamples();
    const int nc = juce::jmin (numChans, main.getNumChannels());
    if (numSamples <= 0 || nc <= 0)
        return;

    if (p.phase != activePhase)
    {
        activePhase = p.phase;
        for (auto& d : det)
        {
            d.natural.reset();
            d.linear.reset();
            for (auto& b : d.bells) b = Bell {};
            d.needsBuild = true;
        }
    }
    if (p.stereo != activeStereo)
    {
        activeStereo = p.stereo;
        for (auto& d : det)
        {
            d.natural.reset();
            d.linear.reset();
            for (auto& b : d.bells) b = Bell {};
            d.needsBuild = true;
        }
    }
    const bool link = activeStereo == Stereo::link || nc == 1;
    const bool ms = ! link && activeStereo == Stereo::midSide;
    const int numDetect = link ? 1 : 2;
    const int latency = latencyFor (p);

    const juce::AudioBuffer<float>* src = (p.external && sidechain != nullptr && sidechain->getNumChannels() > 0) ? sidechain : &main;
    const int srcCh = src->getNumChannels();

    makeupSmooth.setTargetValue (p.autoGain ? juce::Decibels::decibelsToGain (makeupTargetDb) : 1.0f);
    outputSmooth.setTargetValue (juce::Decibels::decibelsToGain (p.outputDb));
    mixSmooth.setTargetValue (juce::jlimit (0.0f, 1.0f, p.mix));

    int pos = 0;
    while (pos < numSamples)
    {
        const int chunk = juce::jmin (numSamples - pos, hop - hopCounter);

        // Detection signal into the analysis ring
        const float* s0 = src->getReadPointer (0, pos);
        const float* s1 = src->getReadPointer (juce::jmin (1, srcCh - 1), pos);
        for (int i = 0; i < chunk; ++i)
        {
            const float l = s0[i], r = (nc > 1 || srcCh > 1) ? s1[i] : s0[i];
            ring[0][(size_t) ringPos] = ms ? 0.5f * (l + r) : l;
            ring[1][(size_t) ringPos] = ms ? 0.5f * (l - r) : r;
            ringPos = (ringPos + 1) % fftSize;
        }
        hopCounter += chunk;
        if (hopCounter >= hop)
        {
            hopCounter = 0;
            runHop (p, numDetect);
        }

        // Keep the dry signal (for Mix and Delta), delayed by the latency
        for (int ch = 0; ch < nc; ++ch)
        {
            const float* x = main.getReadPointer (ch, pos);
            float* dl = dryDelay.getWritePointer (ch);
            float* sc = scratch.getWritePointer (ch);
            int w = dryPos;
            for (int i = 0; i < chunk; ++i)
            {
                dl[w] = x[i];
                int r = w - latency;
                if (r < 0) r += dryLength;
                sc[i] = dl[r];
                if (++w == dryLength) w = 0;
            }
        }
        dryPos = (dryPos + chunk) % dryLength;

        // Wet path
        float* chans[2] = { main.getWritePointer (0, pos), nc > 1 ? main.getWritePointer (1, pos) : nullptr };
        if (ms)
            for (int i = 0; i < chunk; ++i)
            {
                const float l = chans[0][i], r = chans[1][i];
                chans[0][i] = 0.5f * (l + r);
                chans[1][i] = 0.5f * (l - r);
            }

        if (link)
        {
            if (activePhase == Phase::live)       processBells (det[0], chans, nc, chunk);
            else if (activePhase == Phase::natural) det[0].natural.process (chans, nc, chunk);
            else                                  det[0].linear.process (chans, nc, chunk);
        }
        else
        {
            for (int ch = 0; ch < 2; ++ch)
            {
                float* one[1] = { chans[ch] };
                if (activePhase == Phase::live)       processBells (det[(size_t) ch], one, 1, chunk);
                else if (activePhase == Phase::natural) det[(size_t) ch].natural.process (one, 1, chunk);
                else                                  det[(size_t) ch].linear.process (one, 1, chunk);
            }
        }

        if (ms)
            for (int i = 0; i < chunk; ++i)
            {
                const float m = chans[0][i], s = chans[1][i];
                chans[0][i] = m + s;
                chans[1][i] = m - s;
            }

        // Makeup, Mix, Delta, Output
        for (int i = 0; i < chunk; ++i)
        {
            const float mk = makeupSmooth.getNextValue(), og = outputSmooth.getNextValue(), mx = mixSmooth.getNextValue();
            for (int ch = 0; ch < nc; ++ch)
            {
                const float dry = scratch.getSample (ch, i), wet = chans[ch][i];
                const float out = p.delta ? (dry - wet) * mx : dry + mx * (wet * mk - dry);
                chans[ch][i] = out * og;
            }
        }
        pos += chunk;
    }
}
