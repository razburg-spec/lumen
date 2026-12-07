#include "GravityEngine.h"

namespace
{
    constexpr float maxGainReductionDb = 40.0f;
    constexpr float autoGainLimitDb = 24.0f;

    float timeCoeff (float ms, double fs) { return std::exp (-1.0f / (juce::jmax (0.001f, ms) * 0.001f * (float) fs)); }
    float blockCoeff (float seconds, int n, double fs) { return std::exp (-(float) n / (juce::jmax (0.001f, seconds) * (float) fs)); }
    float dbToGain (float db) { return std::exp (db * 0.11512925465f); }   // exactly 1 at 0 dB
    float gainToDb (float g) { return 20.0f * std::log10 (juce::jmax (1.0e-9f, g)); }
    float powerToDb (float p) { return 10.0f * std::log10 (juce::jmax (1.0e-12f, p)); }
}

float GravityEngine::syncReleaseMs (float beats, double bpm)
{
    const double tempo = bpm > 20.0 && bpm < 999.0 ? bpm : 120.0;
    return juce::jlimit (5.0f, 5000.0f, (float) (beats * 60000.0 / tempo));
}

float GravityEngine::staticGainReduction (float levelDb, float thresholdDb, float ratio, const GravityModes::Voice& v)
{
    if (ratio <= 1.0f)
        return 0.0f;

    const float over = levelDb - thresholdDb;
    const float w = v.kneeDb;

    // Vari-Mu style: the effective ratio starts gentle and grows with how far over the threshold we are.
    float r = ratio;
    if (v.ratioGrowth > 0.0f)
    {
        const float t = juce::jlimit (0.0f, 1.0f, (over + 0.5f * w) / (12.0f + w));
        r = 1.0f + (ratio - 1.0f) * (1.0f - v.ratioGrowth * (1.0f - (0.35f + 0.65f * t)));
    }
    const float slope = 1.0f - 1.0f / r;

    float gr;
    if (w <= 0.0f)              gr = over > 0.0f ? slope * over : 0.0f;
    else if (2.0f * over < -w)  gr = 0.0f;
    else if (2.0f * over > w)   gr = slope * over;
    else                        { const float t = over + 0.5f * w; gr = slope * t * t / (2.0f * w); }
    return juce::jlimit (0.0f, maxGainReductionDb, gr);
}

void GravityEngine::prepare (double sampleRate, int maxBlockSize, int numChannels)
{
    fs = sampleRate;
    channels = juce::jlimit (1, 2, numChannels);
    maxBlock = juce::jmax (16, maxBlockSize);

    dry.setSize (2, maxBlock, false, true, true);
    colourBuf.setSize (2, maxBlock, false, true, true);

    os2 = std::make_unique<juce::dsp::Oversampling<float>> ((size_t) channels, 1,
              juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    os4 = std::make_unique<juce::dsp::Oversampling<float>> ((size_t) channels, 2,
              juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    os2->initProcessing ((size_t) maxBlock);
    os4->initProcessing ((size_t) maxBlock);

    colourAmount.reset (sampleRate, 0.05);
    colourPath.reset (sampleRate, 0.02);
    mixAmount.reset (sampleRate, 0.03);
    outGain.reset (sampleRate, 0.05);

    for (int ch = 0; ch < 2; ++ch)
    {
        lowSplit[ch].setCutoff (90.0f, (float) fs);
        topLp[ch].setCutoff (14000.0f, (float) fs);
    }
    reset();
}

int GravityEngine::latencyFor (const Params& p) const
{
    const auto* os = p.oversampling == 2 ? os4.get() : (p.oversampling == 1 ? os2.get() : nullptr);
    return os != nullptr ? juce::jlimit (0, alignSize - 1, (int) std::ceil (os->getLatencyInSamples() - 0.05)) : 0;
}

void GravityEngine::alignInPlace (float* const* ch, int numCh, int n, int latency)
{
    int pos = alignPos;
    for (int i = 0; i < n; ++i)
    {
        for (int c = 0; c < numCh; ++c)
        {
            alignRing[c][pos] = ch[c][i];
            ch[c][i] = alignRing[c][(pos - latency + alignSize) % alignSize];
        }
        pos = (pos + 1) % alignSize;
    }
    alignPos = pos;
}

void GravityEngine::reset()
{
    for (auto& r : alignRing) std::fill (std::begin (r), std::end (r), 0.0f);
    alignPos = 0;
    rmsState = grEnv = grFast = grSlow = lastGainDb = 0.0f;
    for (auto& h : hpf) h.reset();
    for (auto& h : modeHpf) h.reset();
    lastHpf = lastModeHpf = -1.0f;
    for (auto& f : lowSplit) f.reset();
    for (auto& f : topLp) f.reset();
    for (int ch = 0; ch < 2; ++ch) dcIn[ch] = dcOut[ch] = 0.0f;
    inherentEnv = 0.0f;
    if (os2 != nullptr) os2->reset();
    if (os4 != nullptr) os4->reset();
    colourPath.setCurrentAndTargetValue (0.0f);
    colourAmount.setCurrentAndTargetValue (0.0f);
    mixAmount.setCurrentAndTargetValue (1.0f);
    outGain.setCurrentAndTargetValue (1.0f);
    inA = {};
    outA = {};
    autoGainDb = autoGainTarget = 0.0f;
    lastOversampling = -1;
    firstBlock = true;
}

void GravityEngine::process (juce::AudioBuffer<float>& main, const juce::AudioBuffer<float>* sidechain, const Params& p)
{
    const int total = main.getNumSamples();
    const bool wantsKey = p.externalKey;
    const bool haveKey = sidechain != nullptr && sidechain->getNumChannels() > 0 && sidechain->getNumSamples() >= total;
    meters.externalKeyMissing.store (wantsKey && ! haveKey);

    if (firstBlock)
    {
        mixAmount.setCurrentAndTargetValue (p.mix);
        colourAmount.setCurrentAndTargetValue (p.color);
        colourPath.setCurrentAndTargetValue (p.color > 0.0f || ((GravityModes::voice (p.mode).grDrive > 0.0f || GravityModes::voice (p.mode).grEven > 0.0f) && p.ratio > 1.0f) ? 1.0f : 0.0f);
        outGain.setCurrentAndTargetValue (dbToGain (p.makeupDb));
        firstBlock = false;
    }

    for (int start = 0; start < total; start += maxBlock)
        processChunk (main, wantsKey && haveKey ? sidechain : nullptr, start, juce::jmin (maxBlock, total - start), p);
}

void GravityEngine::measure (const float* const* x, const float* const*, int numCh, int n, bool isInput)
{
    auto& a = isInput ? inA : outA;
    const float cMs = timeCoeff (400.0f, fs);
    const float decay = timeCoeff (300.0f, fs);
    for (int i = 0; i < n; ++i)
    {
        float s = 0.0f, pk = 0.0f;
        for (int ch = 0; ch < numCh; ++ch)
        {
            const float v = x[ch][i];
            s += v * v;
            pk = juce::jmax (pk, std::abs (v));
        }
        s /= (float) numCh;
        a.ms = s + (a.ms - s) * cMs;
        a.peak = juce::jmax (pk, a.peak * decay);
    }

    const float levelDb = powerToDb (a.ms);
    if (levelDb < -50.0f)
        return;   // silence: keep the last reading
    const float cLong = blockCoeff (3.0f, n, fs), cCrest = blockCoeff (1.0f, n, fs);
    a.meanDb = levelDb + (a.meanDb - levelDb) * cLong;
    const float dev = levelDb - a.meanDb;
    a.varDb = dev * dev + (a.varDb - dev * dev) * cLong;
    const float crest = gainToDb (a.peak) - levelDb;
    a.crestDb = crest + (a.crestDb - crest) * cCrest;
}

void GravityEngine::processChunk (juce::AudioBuffer<float>& main, const juce::AudioBuffer<float>* key, int start, int n, const Params& p)
{
    const int numCh = juce::jmin (channels, main.getNumChannels());
    const auto& v = GravityModes::voice (p.mode);

    float* ch[2] = { main.getWritePointer (0, start), main.getWritePointer (numCh > 1 ? 1 : 0, start) };
    const float* keyCh[2] = { nullptr, nullptr };
    int keyChannels = 0;
    if (key != nullptr)
    {
        keyChannels = juce::jmin (2, key->getNumChannels());
        for (int c = 0; c < keyChannels; ++c)
            keyCh[c] = key->getReadPointer (c, start);
    }

    // Input metering and analysis.
    float inPeak = 0.0f;
    for (int c = 0; c < numCh; ++c)
    {
        dry.copyFrom (c, 0, ch[c], n);
        inPeak = juce::jmax (inPeak, main.getMagnitude (c, start, n));
    }
    meters.inputPeak.store (juce::jmax (meters.inputPeak.load(), inPeak));
    {
        const float* in[2] = { dry.getReadPointer (0), dry.getReadPointer (numCh > 1 ? 1 : 0) };
        measure (in, nullptr, numCh, n, true);
    }

    // ---- Compressor -------------------------------------------------------------------------
    const bool active = p.ratio > 1.0f;
    float maxGr = 0.0f;
    float releaseUsed = p.releaseMs * v.releaseScale;
    if (p.releaseMode == ReleaseMode::sync)
        releaseUsed = syncReleaseMs (p.syncBeats, p.bpm);   // exactly the note length, no mode scaling

    if (active || grEnv > 0.0f || grFast > 0.0f || grSlow > 0.0f)
    {
        const bool useHpf = p.scHpfHz > 21.0f;
        if (useHpf && std::abs (p.scHpfHz - lastHpf) > 0.01f)
        {
            for (auto& h : hpf) h.set (p.scHpfHz, (float) fs);
            lastHpf = p.scHpfHz;
        }

        const bool useModeHpf = v.detectorHpfHz > 0.0f && keyChannels == 0;
        if (useModeHpf && v.detectorHpfHz != lastModeHpf)
        {
            for (auto& h : modeHpf) h.set (v.detectorHpfHz, (float) fs);
            lastModeHpf = v.detectorHpfHz;
        }
        const float aAtt = timeCoeff (p.attackMs * v.attackScale, fs);
        const float logAtt = std::log (juce::jmax (1.0e-9f, aAtt));
        const float aRel = timeCoeff (releaseUsed, fs);
        const float aAttSlow = timeCoeff (p.attackMs * v.attackScale * 6.0f + 20.0f, fs);
        const float aFast = timeCoeff (v.autoFastMs, fs);
        const float aSlow = timeCoeff (v.autoSlowMs, fs);
        const float cRms = timeCoeff (v.rmsMs, fs);
        const float avg = juce::jlimit (0.0f, 1.0f, p.detector + v.detectorBias);
        const float blend = p.releaseMode == ReleaseMode::manual ? v.autoBlend : 0.0f;
        const bool feedback = p.topology == Topology::feedback;
        const bool autoRel = p.releaseMode == ReleaseMode::automatic;

        for (int i = 0; i < n; ++i)
        {
            // Detector input: the external key, the input (feed-forward) or the output (feedback).
            const float fbGain = feedback ? dbToGain (lastGainDb) : 1.0f;
            float pk = 0.0f, ms = 0.0f;
            const int dCh = keyChannels > 0 ? keyChannels : numCh;
            for (int c = 0; c < dCh; ++c)
            {
                float x = keyChannels > 0 ? keyCh[c][i] : ch[c][i] * fbGain;
                if (useHpf)
                    x = hpf[c].process (x);
                if (useModeHpf)
                    x = modeHpf[c].process (x);
                pk = juce::jmax (pk, std::abs (x));
                ms += x * x;
            }
            ms /= (float) dCh;
            rmsState = ms + (rmsState - ms) * cRms;

            // Peak <-> AVG: blend the instantaneous peak with the averaged level (scaled so a sine
            // reads the same on both).
            const float level = (1.0f - avg) * pk + avg * std::sqrt (2.0f * rmsState);
            const float levelDb = gainToDb (level);

            float target = 0.0f;
            if (active)
            {
                target = staticGainReduction (levelDb, p.thresholdDb, p.ratio, v);
                if (feedback)
                    target = juce::jmin (maxGainReductionDb, target * p.ratio);   // the detector sees the already-reduced output
            }

            // Attack: some circuits grab big overs faster than small ones.
            float att = aAtt;
            if (v.attackCurve > 0.0f && target > grEnv)
                att = std::exp (logAtt * (1.0f + v.attackCurve * juce::jmin (4.0f, (target - grEnv) / 6.0f)));

            // Program-dependent release: a fast stage recovers from short peaks, a slow stage
            // builds up under sustained compression and holds it smoothly.
            grFast = target > grFast ? target + (grFast - target) * att : target + (grFast - target) * aFast;
            grSlow = target > grSlow ? target + (grSlow - target) * aAttSlow : target + (grSlow - target) * aSlow;
            const float autoGr = juce::jmax (grFast, grSlow);
            grEnv = target > grEnv ? target + (grEnv - target) * att : target + (grEnv - target) * aRel;

            float gr;
            if (autoRel)
            {
                gr = autoGr;
                grEnv = gr;
            }
            else
            {
                // Manual / Sync release, with the mode's own share of program dependence.
                gr = grEnv + (juce::jmax (grEnv, autoGr) - grEnv) * blend;
            }
            if (gr < 1.0e-6f)
                gr = grEnv = grFast = grSlow = 0.0f;

            lastGainDb = -gr;
            maxGr = juce::jmax (maxGr, gr);
            if (gr > 0.0f)
            {
                const float g = dbToGain (-gr);
                for (int c = 0; c < numCh; ++c)
                    ch[c][i] *= g;
            }
        }
    }
    meters.gainReductionDb.store (maxGr);
    meters.releaseMsInUse.store (p.releaseMode == ReleaseMode::automatic ? v.autoSlowMs : releaseUsed);

    // ---- Mix ---------------------------------------------------------------------------------
    mixAmount.setTargetValue (p.mix);
    if (mixAmount.isSmoothing() || mixAmount.getTargetValue() < 1.0f)
    {
        for (int i = 0; i < n; ++i)
        {
            const float m = mixAmount.getNextValue();
            for (int c = 0; c < numCh; ++c)
                ch[c][i] = dry.getSample (c, i) + (ch[c][i] - dry.getSample (c, i)) * m;
        }
    }

    // ---- Color -------------------------------------------------------------------------------
    colourAmount.setTargetValue (p.color);
    const bool inherent = (v.grDrive > 0.0f || v.grEven > 0.0f) && active;   // the gain element's own colour while compressing
    colourPath.setTargetValue (p.color > 0.0f || inherent ? 1.0f : 0.0f);
    if (p.oversampling != lastOversampling)
    {
        if (os2 != nullptr) os2->reset();
        if (os4 != nullptr) os4->reset();
        lastOversampling = p.oversampling;
    }
    if (colourPath.isSmoothing() || colourPath.getTargetValue() > 0.0f)
        colourBlock (ch, numCh, n, p, maxGr);   // aligns ch itself before the crossfade
    else
        alignInPlace (ch, numCh, n, latencyFor (p));

    // Output analysis (before the output gain, which doesn't change the shape of the dynamics).
    {
        const float* out[2] = { ch[0], ch[1] };
        measure (out, nullptr, numCh, n, false);
    }
    const float glue = std::sqrt (juce::jmax (0.0f, inA.varDb)) - std::sqrt (juce::jmax (0.0f, outA.varDb));
    meters.glueDb.store (active ? glue : 0.0f);
    meters.punchLossDb.store (active ? inA.crestDb - outA.crestDb : 0.0f);

    // ---- Makeup / Auto Gain ------------------------------------------------------------------
    if (p.autoGain)
    {
        // Level-match the output to the input (slowly, so it never pumps) for honest A/B listening.
        autoGainTarget = juce::jlimit (-autoGainLimitDb, autoGainLimitDb, powerToDb (inA.ms) - powerToDb (outA.ms));
        if (powerToDb (inA.ms) < -60.0f)
            autoGainTarget = autoGainDb;   // hold during silence
        const float c = blockCoeff (1.5f, n, fs);
        autoGainDb = autoGainTarget + (autoGainDb - autoGainTarget) * c;
    }
    else
    {
        autoGainDb = 0.0f;
    }
    meters.autoGainDb.store (autoGainDb);

    outGain.setTargetValue (dbToGain (p.makeupDb + autoGainDb));
    if (outGain.isSmoothing() || outGain.getTargetValue() != 1.0f)
    {
        for (int i = 0; i < n; ++i)
        {
            const float g = outGain.getNextValue();
            for (int c = 0; c < numCh; ++c)
                ch[c][i] *= g;
        }
    }

    float outPeak = 0.0f;
    for (int c = 0; c < numCh; ++c)
        outPeak = juce::jmax (outPeak, main.getMagnitude (c, start, n));
    meters.outputPeak.store (juce::jmax (meters.outputPeak.load(), outPeak));

    // A mono track: keep the second channel buffer in step if the host gave us one.
    if (main.getNumChannels() > numCh)
        for (int c = numCh; c < main.getNumChannels(); ++c)
            main.copyFrom (c, start, main, 0, start, n);
}

void GravityEngine::colourBlock (float* const* ch, int numCh, int n, const Params& p, float grDb)
{
    const auto& v = GravityModes::voice (p.mode);

    // Work on a copy so the colored signal can be crossfaded in and out without clicks.
    for (int c = 0; c < numCh; ++c)
        colourBuf.copyFrom (c, 0, ch[c], n);

    const float amountNow = colourAmount.getCurrentValue();
    colourAmount.skip (n);
    const float amount = 0.5f * (amountNow + colourAmount.getCurrentValue());

    // Low-end weight before the nonlinearity ("transformer" bloom).
    const float lowGain = dbToGain (v.lowWeight * amount) - 1.0f;
    if (lowGain != 0.0f)
        for (int c = 0; c < numCh; ++c)
        {
            auto* d = colourBuf.getWritePointer (c);
            for (int i = 0; i < n; ++i)
                d[i] += lowSplit[c].lowpass (d[i]) * lowGain;
        }

    // Nonlinear stage: a soft saturator with a mode-specific mix of even (asymmetric) and odd
    // (symmetric) harmonics. Unity gain for small signals, so Color adds harmonics, not level.
    const float k = 1.0f + amount * v.driveRange * (0.25f + 0.75f * v.oddHarmonics) + v.grColour * grDb * amount * 4.0f;
    const float asym = v.evenHarmonics * amount * 0.5f * (1.0f + v.grColour * grDb);
    // Level compensation: a typical bus level (about -10 dBFS peaks) comes out at the same level.
    constexpr float ref = 0.3f;
    const float makeup = (k * ref) / std::tanh (k * ref);

    // The gain element's own distortion: it grows with how hard the element works (gain reduction,
    // up to 20 dB) rather than with the signal level, so its character stays the same on quiet
    // and loud material. Scaled to the signal's envelope; peaks well above it are bounded.
    float level = 0.0f;
    for (int c = 0; c < numCh; ++c)
        level = juce::jmax (level, colourBuf.getRMSLevel (c, 0, n) * 1.41421356f);
    const float cEnv = blockCoeff (0.05f, n, fs);
    inherentEnv = juce::jmax (1.0e-4f, level + (inherentEnv - level) * cEnv);
    const float grIn = juce::jmin (20.0f, grDb);
    const float even2 = juce::jmin (0.15f, v.grEven * grIn), odd3 = juce::jmin (0.15f, v.grDrive * grIn);
    const float env = inherentEnv, invEnv = 1.0f / inherentEnv;
    const bool element = even2 > 0.0f || odd3 > 0.0f;
    const bool colour = amount > 0.0f;
    auto shape = [=] (float x)
    {
        if (element)
        {
            const float r = juce::jlimit (-1.5f, 1.5f, x * invEnv);
            x += env * (even2 * r * r - odd3 * r * r * r);
        }
        if (! colour)
            return x;
        const float u = k * x;
        return makeup * std::tanh (u + asym * u * u) / k;
    };

    juce::dsp::AudioBlock<float> block (colourBuf.getArrayOfWritePointers(), (size_t) numCh, (size_t) n);
    juce::dsp::Oversampling<float>* os = p.oversampling == 2 ? os4.get() : (p.oversampling == 1 ? os2.get() : nullptr);
    if (os != nullptr)
    {
        auto up = os->processSamplesUp (block);
        for (size_t c = 0; c < up.getNumChannels(); ++c)
        {
            auto* d = up.getChannelPointer (c);
            for (size_t i = 0; i < up.getNumSamples(); ++i)
                d[i] = shape (d[i]);
        }
        os->processSamplesDown (block);
    }
    else
    {
        for (int c = 0; c < numCh; ++c)
        {
            auto* d = colourBuf.getWritePointer (c);
            for (int i = 0; i < n; ++i)
                d[i] = shape (d[i]);
        }
    }

    // Remove the DC the even harmonics create, soften the top a touch, then crossfade in.
    const float rDc = timeCoeff (1000.0f / (2.0f * juce::MathConstants<float>::pi * 8.0f), fs);
    const float top = v.topSoftening * amount;
    for (int c = 0; c < numCh; ++c)
    {
        auto* d = colourBuf.getWritePointer (c);
        for (int i = 0; i < n; ++i)
        {
            const float y = d[i] - dcIn[c] + rDc * dcOut[c];
            dcIn[c] = d[i];
            dcOut[c] = y;
            d[i] = top > 0.0f ? y + (topLp[c].lowpass (y) - y) * top : y;
        }
    }

    alignInPlace (ch, numCh, n, latencyFor (p));   // the plain signal, delayed like the colour path
    for (int i = 0; i < n; ++i)
    {
        const float w = colourPath.getNextValue();
        for (int c = 0; c < numCh; ++c)
            ch[c][i] += (colourBuf.getSample (c, i) - ch[c][i]) * w;
    }
}
