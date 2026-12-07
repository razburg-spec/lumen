#include "VertexEngine.h"

namespace
{
    constexpr float ln10over20 = 0.11512925464970228f;
    inline float dbToGain (float db) { return std::exp (db * ln10over20); }
    inline float gainToDb (float g)  { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }

    // Ember: asymmetric soft saturation (even and odd harmonics), unity slope at zero.
    inline float tube (float x, float drive, float bias)
    {
        const float tb = std::tanh (drive * bias);
        const float slope = drive * (1.0f - tb * tb);
        return (std::tanh (drive * (x + bias)) - tb) / slope;
    }
}

//==============================================================================
void VertexEngine::prepare (double sampleRate, int maxBlockSize, int numChannels)
{
    fs = sampleRate;
    maxBlock = juce::jmax (1, maxBlockSize);
    channels = juce::jlimit (1, 2, numChannels);

    maxLatencyLinear = maxLatencyMinimum = 0;
    for (int s = 1; s <= maxStages; ++s)
    {
        using OS = juce::dsp::Oversampling<float>;
        // Linear phase: no fractional-delay allpass (it would bend the phase); the fraction is padded at the oversampled rate.
        osLinear[s - 1]  = std::make_unique<OS> ((size_t) channels, (size_t) s, OS::filterHalfBandFIREquiripple, true, false);
        osMinimum[s - 1] = std::make_unique<OS> ((size_t) channels, (size_t) s, OS::filterHalfBandPolyphaseIIR, true, true);
        osLinear[s - 1]->initProcessing ((size_t) maxBlock);
        osMinimum[s - 1]->initProcessing ((size_t) maxBlock);
        maxLatencyLinear  = juce::jmax (maxLatencyLinear,  (int) std::ceil (osLinear[s - 1]->getLatencyInSamples()));
        maxLatencyMinimum = juce::jmax (maxLatencyMinimum, (int) std::ceil (osMinimum[s - 1]->getLatencyInSamples()));
    }

    guardLookahead = juce::jmax (4, (int) std::round (fs * 0.0004));
    splitDelayBase = vtx::BoxLowpass3::lengthFor (fs, 60.0);
    splitDelayBase = 3 * (splitDelayBase - 1) / 2;
    raw.setSize (channels, maxBlock);
    inputGain.reset (fs, 0.03);
    widthGain.reset (fs, 0.03);
    outGain.reset (fs, 0.03);
    loudness.prepare (fs, channels);
    assistMeter.prepare (fs, channels);
    assistLow.set (120.0f, fs);
    histPeriod = juce::jmax (1, (int) std::round (fs * 0.02));

    // Grow every delay line and envelope to its largest size now (5 ms lookahead at 32x, the longest
    // Bass Protect split), so changing a setting later never allocates memory on the audio thread.
    for (const bool linear : { true, false })
    {
        Params big;
        big.lookaheadMs = 5.0f;
        big.linearPhase = linear;
        big.oversamplingStages = 4;
        big.renderStages = maxStages;
        big.offline = true;
        configured = false;
        configure (big);
    }
    for (int c = 0; c < 2; ++c)
    {
        const int factor = 1 << maxStages;
        boxSplit[c].setLength (vtx::BoxLowpass3::lengthFor (fs * factor, 60.0f));
        splitLowDelay[c].setLength (splitDelayBase * factor);
    }
    bassHz = -1.0f;
    configured = false;
    reset();
}

void VertexEngine::reset()
{
    for (int s = 0; s < maxStages; ++s)
    {
        if (osLinear[s] != nullptr) osLinear[s]->reset();
        if (osMinimum[s] != nullptr) osMinimum[s]->reset();
    }
    mainEnv.reset(); bassEnv.reset(); guardEnv.reset();
    for (int c = 0; c < 2; ++c)
    {
        lowDelay[c].reset(); fullDelay[c].reset(); osPad[c].reset(); guardDelay[c].reset();
        boxSplit[c].reset(); splitInDelay[c].reset(); splitLowDelay[c].reset();
        guardTp[c].reset(); meterTp[c].reset();
        bassSplit[c].reset();
        dcIn[c] = dcOut[c] = 0.0f;
        ditherError[c] = 0.0f;
    }
    monoSplit[0].reset(); monoSplit[1].reset(); widthSplit.reset();
    lowFast = lowSlow = lowHit = 0.0f;
    powMid = powSide = powSideHigh = 0.0f; widthComp = 1.0f;
    corrLR = corrLL = corrRR = 0.0f;
    histCounter = 0; histIn = histOut = histGr = 0.0f;
}

juce::dsp::Oversampling<float>* VertexEngine::oversampler (bool linear, int stages) const
{
    if (stages <= 0) return nullptr;
    return (linear ? osLinear : osMinimum)[juce::jlimit (1, maxStages, stages) - 1].get();
}

int VertexEngine::latencyFor (const Params& p) const
{
    const int la = (int) std::round (juce::jlimit (0.0f, 5.0f, p.lookaheadMs) * fs / 1000.0);
    return (p.linearPhase ? maxLatencyLinear + splitDelayBase : maxLatencyMinimum) + la + guardLookahead + vtx::TruePeakDetector::delay;
}

void VertexEngine::configure (const Params& p)
{
    const int stages = juce::jlimit (0, maxStages, effectiveStages (p));
    const int la = (int) std::round (juce::jlimit (0.0f, 5.0f, p.lookaheadMs) * fs / 1000.0);
    if (configured && stages == curStages && la == curLookahead && p.linearPhase == curLinear && p.softEnvelope == curSoft)
        return;

    curStages = stages; curLookahead = la; curLinear = p.linearPhase; curSoft = p.softEnvelope;
    lookaheadBase = la;
    const int factor = 1 << stages;
    const int laOs = la * factor;

    mainEnv.configure (laOs, p.softEnvelope);
    bassEnv.configure (laOs, p.softEnvelope);
    for (int c = 0; c < 2; ++c)
    {
        lowDelay[c].setLength (laOs);
        fullDelay[c].setLength (laOs);
        bassSplit[c].reset();
    }

    // Pad every factor to the slowest one, at the oversampled rate (fractional host-rate latencies
    // of the linear-phase filters are whole samples there).
    double osLatency = 0.0;
    if (auto* os = oversampler (curLinear, stages))
    {
        os->reset();
        osLatency = os->getLatencyInSamples();
    }
    const int maxLat = curLinear ? maxLatencyLinear : maxLatencyMinimum;
    curPadOs = juce::jmax (0, (int) std::round ((maxLat - osLatency) * factor));
    bassHz = -1.0f;   // rebuild the Bass Protect split for this rate
    for (int c = 0; c < 2; ++c)
    {
        osPad[c].setLength (curPadOs);
        splitInDelay[c].setLength (curLinear ? splitDelayBase * factor : 0);
        guardDelay[c].setLength (guardLookahead + vtx::TruePeakDetector::delay);
        guardTp[c].reset();
    }
    guardEnv.configure (guardLookahead, true, 1);
    meters.oversamplingInUse = factor;
    configured = true;
}

void VertexEngine::startAssistant()
{
    assistant.restart = true;
    assistant.progress = 0.0f;
    assistant.state = Assistant::listening;
}

//==============================================================================
void VertexEngine::process (juce::AudioBuffer<float>& main, const Params& p)
{
    const int n = main.getNumSamples();
    const int nc = juce::jmin (channels, main.getNumChannels());
    if (n <= 0 || nc <= 0)
        return;
    if (n > maxBlock)
    {
        // Hosts may send more than promised: split.
        for (int s = 0; s < n; s += maxBlock)
        {
            const int len = juce::jmin (maxBlock, n - s);
            juce::AudioBuffer<float> view (main.getArrayOfWritePointers(), main.getNumChannels(), s, len);
            process (view, p);
        }
        return;
    }

    if (meters.resetRequested.exchange (false))
    {
        loudness.reset();
        meters.truePeakMaxDb = -100.0f;
    }
    if (assistant.state.load() == Assistant::listening)
        runAssistant (main, n);

    configure (p);

    // Input gain and the stereo stage at the host rate.
    inputGain.setTargetValue (dbToGain (p.inputDb));
    for (int i = 0; i < n; ++i)
    {
        const float g = inputGain.getNextValue();
        for (int c = 0; c < nc; ++c)
            main.getWritePointer (c)[i] *= g;
    }
    if (nc == 2)
        stereoStage (main, n, p);

    float inPeak = 0.0f;
    for (int c = 0; c < nc; ++c)
        inPeak = juce::jmax (inPeak, main.getMagnitude (c, 0, n));

    // Oversampled limiter.
    float grDb = 0.0f, bassGrDb = 0.0f;
    juce::dsp::AudioBlock<float> base = juce::dsp::AudioBlock<float> (main).getSubsetChannelBlock (0, (size_t) nc).getSubBlock (0, (size_t) n);
    if (auto* os = oversampler (curLinear, curStages))
    {
        auto up = os->processSamplesUp (base);
        limitOversampled (up, p, grDb, bassGrDb);
        os->processSamplesDown (base);
    }
    else
        limitOversampled (base, p, grDb, bassGrDb);

    guardAndFinish (main, n, p, grDb);

    meters.inputPeak = juce::jmax (meters.inputPeak.load(), inPeak);
    updateMeters (main, main, n, grDb, bassGrDb);
}

void VertexEngine::stereoStage (juce::AudioBuffer<float>& main, int n, const Params& p)
{
    widthGain.setTargetValue (juce::jlimit (0.0f, 2.0f, p.width));
    const bool mono = p.monoBassHz > 0.0f;
    if (! mono && ! widthGain.isSmoothing() && std::abs (widthGain.getTargetValue() - 1.0f) < 1.0e-6f)
    {
        widthComp = 1.0f;
        return;   // untouched
    }
    if (mono && std::abs (p.monoBassHz - monoHz) > 0.01f)
    {
        monoSplit[0].set (p.monoBassHz, fs);
        monoSplit[1].set (p.monoBassHz, fs);
        monoHz = p.monoBassHz;
    }
    // Width works above the low end only: below ~250 Hz (or the Mono Bass frequency, if higher)
    // the side keeps its own level, so widening never adds boom or out-of-phase bass.
    const float splitHz = juce::jmax (250.0f, p.monoBassHz);
    if (std::abs (splitHz - widthHz) > 0.01f)
    {
        widthSplit.set (splitHz, fs);
        widthHz = splitHz;
    }
    const float powCoeff = (float) (1.0 - std::exp (-1.0 / (0.3 * fs)));
    const float compCoeff = (float) (1.0 - std::exp (-1.0 / (0.5 * fs)));

    auto* l = main.getWritePointer (0);
    auto* r = main.getWritePointer (1);
    for (int i = 0; i < n; ++i)
    {
        const float wTarget = widthGain.getNextValue();
        float m = 0.5f * (l[i] + r[i]);
        float s = 0.5f * (l[i] - r[i]);
        // Mono Bass: 4th-order high-pass on the side signal only (the mid keeps all its low end).
        if (mono)
            s = monoSplit[1].highpass (monoSplit[0].highpass (s));
        const float sLow = widthSplit.lowpass (s);
        const float sHigh = s - sLow;   // complementary: sLow + sHigh = s exactly

        powMid += (m * m - powMid) * powCoeff;
        powSide += (s * s - powSide) * powCoeff;
        powSideHigh += (sHigh * sHigh - powSideHigh) * powCoeff;

        // Widening stops before the sides outweigh the centre (correlation would go negative).
        float w = wTarget;
        if (w > 1.0f && powSideHigh > 1.0e-12f)
        {
            const float room = powMid - (powSide - powSideHigh);   // what the high side may grow to
            const float maxW = room > powSideHigh ? std::sqrt (room / powSideHigh) : 1.0f;
            w = juce::jlimit (1.0f, wTarget, maxW);
        }
        // Narrowing works on the whole side (0% = mono); widening only above the split.
        const float sOut = w < 1.0f ? w * s : sLow + w * sHigh;

        // Loudness compensation: the total energy (mid + side) stays where it was, within +-3 dB.
        const float before = powMid + powSide;
        const float after = w < 1.0f ? powMid + w * w * powSide : powMid + (powSide - powSideHigh) + w * w * powSideHigh;
        const float target = after > 1.0e-12f && before > 1.0e-12f ? juce::jlimit (0.708f, 1.413f, std::sqrt (before / after)) : 1.0f;
        widthComp += (target - widthComp) * compCoeff;

        l[i] = widthComp * (m + sOut);
        r[i] = widthComp * (m - sOut);
    }
}

void VertexEngine::limitOversampled (juce::dsp::AudioBlock<float>& block, const Params& p, float& blockGr, float& blockBassGr)
{
    const int nc = (int) block.getNumChannels();
    const int n = (int) block.getNumSamples();
    const int factor = 1 << curStages;
    const double osRate = fs * factor;
    const bool ember = p.mode == Mode::ember;

    // Release: Ember breathes a little slower, like a valve limiter.
    const float relMs = juce::jlimit (1.0f, 2000.0f, p.releaseMs) * (ember ? 1.4f : 1.0f);
    mainEnv.setRelease ((float) (relMs * osRate / 1000.0), p.autoRelease, (float) (0.06 * osRate));
    // The low band recovers as fast as a kick decays, so it never stays thinned out.
    bassEnv.setRelease ((float) (60.0 * osRate / 1000.0), false);
    lowFastDecay = (float) std::exp (-1.0 / (0.004 * osRate));
    lowSlowAttack = (float) (1.0 - std::exp (-1.0 / (0.03 * osRate)));
    lowSlowRelease = (float) (1.0 - std::exp (-1.0 / (0.25 * osRate)));
    lowHitUp = (float) (1.0 - std::exp (-1.0 / (0.001 * osRate)));
    lowHitDown = (float) (1.0 - std::exp (-1.0 / (0.06 * osRate)));

    if (std::abs (p.bassFreqHz - bassHz) > 0.01f || bassHz < 0.0f)
    {
        for (int c = 0; c < 2; ++c)
        {
            bassSplit[c].set (p.bassFreqHz, osRate);
            if (curLinear)
            {
                const int maxDelay = splitDelayBase * factor;
                int m = vtx::BoxLowpass3::lengthFor (osRate, juce::jmax (60.0f, p.bassFreqHz));
                while (3 * (m - 1) / 2 > maxDelay && m > 1) m -= 2;
                boxSplit[c].setLength (m);
                splitLowDelay[c].setLength (maxDelay - boxSplit[c].delay());
            }
        }
        bassHz = p.bassFreqHz;
    }

    // Per-block targets, ramped across the block.
    const float warmthTarget = ember ? juce::jlimit (0.0f, 1.0f, p.warmth) : 0.0f;
    const float kneeTarget = ember ? 2.0f + 4.0f * warmthTarget : 0.0f;          // soft knee width (dB)
    const float ceilTarget = dbToGain (juce::jlimit (-24.0f, 0.0f, p.ceilingDb)) * 0.995f;   // guard keeps the last 0.04 dB
    const float bassTarget = juce::jlimit (0.0f, 1.0f, p.bassProtect);
    const float inv = 1.0f / (float) n;
    const float dW = (warmthTarget - prevWarmth) * inv, dK = (kneeTarget - prevKnee) * inv,
                dC = (ceilTarget - prevCeiling) * inv, dB = (bassTarget - prevBass) * inv;
    float w = prevWarmth, knee = prevKnee, ceil = prevCeiling, bass = prevBass;

    const float dcCoeff = (float) (1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * 5.0 / osRate));
    float* ch[2] = { block.getChannelPointer (0), nc > 1 ? block.getChannelPointer (1) : nullptr };

    float maxGr = 0.0f, maxBass = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        w += dW; knee += dK; ceil += dC; bass += dB;
        const float ceilDb = gainToDb (ceil);
        const float kneeStart = knee > 0.0f ? ceil * dbToGain (-0.5f * knee) : ceil;

        float low[2] {}, high[2] {}, est[2] {}, x[2] {};
        float bassReq = 0.0f;
        for (int c = 0; c < nc; ++c)
        {
            float xs = ch[c][i];
            if (w > 0.0f)
            {
                // Saturation on the difference only, DC-blocked: at 0% Ember is bit-exact.
                const float diff = tube (xs, 1.0f + 2.5f * w, 0.16f * w) - xs;
                dcIn[c] += (diff - dcIn[c]) * dcCoeff;
                xs += w * (diff - dcIn[c]);
            }
            if (curLinear)
            {
                // Linear-phase split: the low band lines up with the delayed input exactly.
                const float lowNow = boxSplit[c].process (xs);
                xs = splitInDelay[c].process (xs);
                low[c] = splitLowDelay[c].process (lowNow);
            }
            else
                low[c] = bassSplit[c].lowpass (xs);
            x[c] = xs;
            high[c] = xs - low[c];
        }

        // Bass Protect acts on low-end *hits* (a kick) only: a fast and a slow envelope of the low
        // band tell an attack from sustained bass. Sustained bass (an 808, a bass line) is limited
        // with the rest of the mix, so the low end is never thinned out.
        float hit = 0.0f;
        if (bass > 0.0f)
        {
            float la = std::abs (low[0]);
            if (nc > 1) la = std::max (la, std::abs (low[1]));
            lowFast = std::max (la, lowFast * lowFastDecay);
            lowSlow += (lowFast - lowSlow) * (lowFast > lowSlow ? lowSlowAttack : lowSlowRelease);
            const float target = lowFast > 1.0e-4f ? juce::jlimit (0.0f, 1.0f, (lowFast / (lowSlow + 1.0e-9f) - 1.05f) / 0.6f) : 0.0f;
            lowHit += (target - lowHit) * (target > lowHit ? lowHitUp : lowHitDown);
            hit = lowHit;
        }
        const float share = bass * hit;

        for (int c = 0; c < nc; ++c)
        {
            const float xs = x[c];
            float gT = 1.0f;
            const float ax = std::abs (xs);
            if (share > 0.0f && ax > ceil)
            {
                // The low band alone takes its share of the reduction this sample needs (at most 8 dB).
                const float s = xs >= 0.0f ? 1.0f : -1.0f;
                const float lowS = low[c] * s, highS = high[c] * s;
                float g = 1.0f;
                if (lowS > 1.0e-9f)
                    g = juce::jlimit (0.4f, 1.0f, (ceil - highS) / lowS);
                gT = 1.0f - share * (1.0f - g);
                bassReq = std::max (bassReq, -gainToDb (gT));
            }
            est[c] = gT < 1.0f ? gT * low[c] + high[c] : xs;
        }

        const float bassGr = bassEnv.process (bassReq);
        const float gLow = bassGr > 0.0f ? dbToGain (-bassGr) : 1.0f;

        float level = std::abs (est[0]);
        if (nc > 1) level = std::max (level, std::abs (est[1]));
        float req = 0.0f;
        if (level > kneeStart)
        {
            const float over = gainToDb (level) - ceilDb;
            if (knee <= 0.0f || over >= 0.5f * knee)
                req = std::max (0.0f, over);
            else
            {
                const float t = over + 0.5f * knee;
                req = t * t / (2.0f * knee);
            }
        }
        const float gr = mainEnv.process (req);
        const float g = gr > 0.0f ? dbToGain (-gr) : 1.0f;

        for (int c = 0; c < nc; ++c)
        {
            const float ld = lowDelay[c].process (low[c]);
            const float xd = fullDelay[c].process (x[c]);
            const float limited = gLow < 1.0f ? g * (xd - (1.0f - gLow) * ld) : g * xd;
            ch[c][i] = osPad[c].process (p.delta ? xd - limited : limited);
        }
        maxGr = std::max (maxGr, gr);
        maxBass = std::max (maxBass, bassGr);
    }
    prevWarmth = warmthTarget; prevKnee = kneeTarget; prevCeiling = ceilTarget; prevBass = bassTarget;
    blockGr = maxGr;
    blockBassGr = maxBass;
}

void VertexEngine::guardAndFinish (juce::AudioBuffer<float>& main, int n, const Params& p, float& blockGr)
{
    const int nc = juce::jmin (channels, main.getNumChannels());
    const float ceil = dbToGain (juce::jlimit (-24.0f, 0.0f, p.ceilingDb)) * 0.9989f;   // 0.01 dB under the ceiling
    guardEnv.setRelease ((float) (fs * 0.015), false);
    outGain.setTargetValue (p.levelMatch && ! p.delta ? dbToGain (-p.inputDb) : 1.0f);

    float lsb = 0.0f;
    if (p.ditherBits > 0 && ! p.delta)
        lsb = 1.0f / (float) (1 << (juce::jlimit (8, 24, p.ditherBits) - 1));

    float maxGuard = 0.0f;
    float* ch[2] = { main.getWritePointer (0), nc > 1 ? main.getWritePointer (1) : nullptr };
    for (int i = 0; i < n; ++i)
    {
        float v[2] {}, req = 0.0f;
        // Level Match gain is applied before the guard sees the signal, so it can never push the
        // output over the ceiling (it used to come after the guard: +12 dB over with Input at -12).
        const float og = outGain.getNextValue();
        for (int c = 0; c < nc; ++c)
        {
            v[c] = ch[c][i] * og;
            const float tp = guardTp[c].push (v[c]);
            const float det = p.truePeak ? tp : guardTp[c].samplePeak();
            if (det > ceil)
                req = std::max (req, gainToDb (det / ceil));
        }
        const float gr = guardEnv.process (p.delta ? 0.0f : req);
        const float g = gr > 0.0f ? dbToGain (-gr) : 1.0f;
        maxGuard = std::max (maxGuard, gr);
        for (int c = 0; c < nc; ++c)
        {
            float y = guardDelay[c].process (v[c]) * g;
            if (p.delta)
                y = juce::jlimit (-1.0f, 1.0f, y);
            if (lsb > 0.0f)
            {
                // TPDF dither, first-order noise shaping.
                const float shaped = y - ditherError[c];
                const float noise = (rng.nextFloat() - rng.nextFloat()) * lsb;
                const float q = std::round ((shaped + noise) / lsb) * lsb;
                ditherError[c] = q - shaped;
                y = q;
            }
            ch[c][i] = y;
        }
    }
    blockGr += maxGuard;
    meters.guardReductionDb = maxGuard;
}

void VertexEngine::updateMeters (const juce::AudioBuffer<float>&, const juce::AudioBuffer<float>& out, int n, float grDb, float bassGrDb)
{
    const int nc = juce::jmin (channels, out.getNumChannels());
    float outPeak = 0.0f;
    for (int c = 0; c < nc; ++c)
        outPeak = juce::jmax (outPeak, out.getMagnitude (c, 0, n));
    meters.outputPeak = juce::jmax (meters.outputPeak.load(), outPeak);
    meters.gainReductionDb = grDb;
    meters.bassReductionDb = bassGrDb;

    loudness.process (out.getArrayOfReadPointers(), nc, n);

    float tpMax = 0.0f;
    const float corrCoeff = (float) (1.0 - std::exp (-1.0 / (0.3 * fs)));
    for (int i = 0; i < n; ++i)
    {
        for (int c = 0; c < nc; ++c)
            tpMax = std::max (tpMax, meterTp[c].push (out.getSample (c, i)));
        if (nc == 2)
        {
            const float l = out.getSample (0, i), r = out.getSample (1, i);
            corrLR += (l * r - corrLR) * corrCoeff;
            corrLL += (l * l - corrLL) * corrCoeff;
            corrRR += (r * r - corrRR) * corrCoeff;
        }
    }
    const float tpDb = gainToDb (tpMax);
    if (tpDb > meters.truePeakMaxDb.load())
        meters.truePeakMaxDb = tpDb;
    const float denom = std::sqrt (corrLL * corrRR);
    meters.correlation = nc == 2 && denom > 1.0e-9f ? juce::jlimit (-1.0f, 1.0f, corrLR / denom) : 1.0f;

    // Waveform history: input (into the limiter, after Input), output, gain reduction.
    histIn = juce::jmax (histIn, meters.inputPeak.load());
    histOut = juce::jmax (histOut, outPeak);
    histGr = juce::jmax (histGr, grDb);
    histCounter += n;
    while (histCounter >= histPeriod)
    {
        histCounter -= histPeriod;
        const int w = (meters.historyWrite.load() + 1) % Meters::historySize;
        meters.histIn[(size_t) w] = histIn;
        meters.histOut[(size_t) w] = histOut;
        meters.histGr[(size_t) w] = histGr;
        meters.historyWrite = w;
        histIn = histOut = histGr = 0.0f;
    }
}

void VertexEngine::runAssistant (const juce::AudioBuffer<float>& in, int n)
{
    if (assistant.restart.exchange (false))
    {
        assistMeter.reset();
        assistLow.reset();
        assistLowEnergy = assistAllEnergy = assistSeconds = 0.0;
        assistPeak = 0.0f;
    }
    const int nc = juce::jmin (channels, in.getNumChannels());
    assistMeter.process (in.getArrayOfReadPointers(), nc, n);
    double e = 0.0;
    for (int i = 0; i < n; ++i)
    {
        float m = 0.0f;
        for (int c = 0; c < nc; ++c)
        {
            const float x = in.getSample (c, i);
            m += x;
            assistPeak = std::max (assistPeak, std::abs (x));
        }
        m /= (float) nc;
        const float lo = assistLow.lowpass (m);
        assistLowEnergy += (double) lo * lo;
        e += (double) m * m;
    }
    assistAllEnergy += e;
    if (e / n > 1.0e-6)   // count only music, not silence (-60 dBFS)
        assistSeconds += n / fs;
    assistant.progress = (float) juce::jmin (1.0, assistSeconds / Assistant::listenSeconds);
    if (assistSeconds >= Assistant::listenSeconds)
    {
        assistant.inputLufs = assistMeter.integrated() > -99.0f ? assistMeter.integrated() : assistMeter.shortTerm();
        assistant.peakDb = gainToDb (assistPeak);
        assistant.lowRatio = assistAllEnergy > 0.0 ? (float) (assistLowEnergy / assistAllEnergy) : 0.0f;
        assistant.lraLu = assistMeter.range();
        assistant.state = Assistant::done;
    }
}

VertexEngine::Suggestion VertexEngine::suggest (float targetLufs, float targetCeilingDb, float inputLufs, float peakDb, float lowRatio, float lraLu)
{
    Suggestion s {};
    s.ceilingDb = targetCeilingDb;
    float gain = targetLufs - inputLufs;
    // Limiting takes some loudness back: add a little for the peaks that will be shaved.
    const float shaved = juce::jmax (0.0f, peakDb + gain - targetCeilingDb);
    gain += juce::jmin (3.0f, 0.12f * shaved);
    s.inputDb = juce::jlimit (-12.0f, 24.0f, std::round (gain * 10.0f) / 10.0f);
    s.bassProtect = lowRatio > 0.5f ? 60.0f : lowRatio > 0.35f ? 40.0f : lowRatio > 0.2f ? 20.0f : 0.0f;
    s.releaseMs = lraLu > 8.0f ? 200.0f : lraLu < 4.0f ? 60.0f : 120.0f;
    s.lookaheadMs = 1.5f;

    auto db = [] (float v) { return (v >= 0.0f ? "+" : "-") + juce::String (std::abs (v), 1); };
    s.summary = "Input " + db (s.inputDb) + " dB for " + juce::String (targetLufs, 0) + " LUFS, ceiling " + juce::String (targetCeilingDb, 1) + " dBTP";
    if (s.bassProtect > 0.0f)
        s.summary << ", Bass Protect " << juce::String (juce::roundToInt (s.bassProtect)) << "%";
    return s;
}
