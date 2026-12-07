#include "RazorEngine.h"

namespace
{
    constexpr float ln10over20 = 0.11512925464970228f;
    inline float dbToGain (float db) { return std::exp (db * ln10over20); }
    inline float gainToDb (float g)  { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }

    inline double logCosh (double a)
    {
        a = std::abs (a);
        return a + std::log1p (std::exp (-2.0 * a)) - 0.69314718055994531;
    }
}

//==============================================================================
// Curve family

double RazorEngine::g (double u, const Side& s)
{
    if (u <= s.t) return u;
    if (s.hard) return 1.0;
    return s.t + s.k * std::tanh ((u - s.t) / s.k);
}

double RazorEngine::D (double u, const Side& s)
{
    if (u <= s.t) return 0.0;
    const double z = u - s.t;
    if (s.hard) return -0.5 * z * z;                                  // integral of (1 - v) from 1 to u
    return s.k * s.k * logCosh (z / s.k) - 0.5 * z * z;              // integral of (t + k tanh((v-t)/k) - v)
}

void RazorEngine::Curve::set (float shape, float warmth)
{
    const double t = kneeStart (shape);
    const double w = juce::jlimit (0.0f, 1.0f, warmth);
    pos = side (t);
    neg = side (t * (1.0 - 0.5 * w));   // Warmth: the negative side bends earlier...
    negScale = 1.0 - 0.3 * w;           // ...and flattens lower: even harmonics
}

double RazorEngine::Curve::clip (double x, double c) const
{
    if (x >= 0.0) return c * g (x / c, pos);
    const double cn = c * negScale;
    return -cn * g (-x / cn, neg);
}

double RazorEngine::Curve::residual (double x, double c) const
{
    return clip (x, c) - x;
}

double RazorEngine::Curve::residualIntegral (double x, double c) const
{
    if (x >= 0.0) return c * c * D (x / c, pos);
    const double cn = c * negScale;
    return cn * cn * D (-x / cn, neg);
}

float RazorEngine::curve (float x, float shape, float warmth)
{
    Curve c;
    c.set (shape, warmth);
    return (float) c.clip (x, 1.0);
}

double RazorEngine::Adaa::process (double x, double c, const Curve& cv)
{
    // The residual averaged over the last step is centred half a sample back; the mean of two
    // consecutive estimates is centred one sample back, where the dry is exact (x1). Whole-sample
    // delay, so the latency stays exact at every oversampling factor.
    const double dx = x - x1;
    const double dNow = std::abs (dx) > 1.0e-7 ? (cv.residualIntegral (x, c) - cv.residualIntegral (x1, c)) / dx
                                               : cv.residual (0.5 * (x + x1), c);
    const double y = x1 + 0.5 * (dNow + d1);
    x1 = x; d1 = dNow;
    return y;
}

//==============================================================================
void RazorEngine::Lr4::set (double hz, double rate)
{
    g = std::tan (juce::MathConstants<double>::pi * juce::jlimit (10.0, 0.45 * rate, hz) / rate);
}

void RazorEngine::Lr4::process (double x, double& low, double& high)
{
    auto svf = [this] (double in, double* st, double& lp, double& hp)
    {
        const double h = 1.0 / (1.0 + k * g + g * g);
        hp = (in - (k + g) * st[0] - st[1]) * h;
        const double v1 = g * hp;
        const double bp = v1 + st[0];
        st[0] = bp + v1;
        const double v2 = g * bp;
        lp = v2 + st[1];
        st[1] = lp + v2;
    };
    double lp1, hp1, lp2, hp2, unused;
    svf (x, s[0], lp1, unused);
    svf (lp1, s[1], lp2, unused);
    svf (x, s[2], unused, hp1);
    svf (hp1, s[3], unused, hp2);
    low = lp2;
    high = hp2;   // LR4: the bands sum to an all-pass, in phase at the crossover
}

//==============================================================================
void RazorEngine::prepare (double sampleRate, int maxBlockSize, int numChannels)
{
    fs = sampleRate;
    maxBlock = juce::jmax (1, maxBlockSize);
    channels = juce::jlimit (1, 2, numChannels);

    maxLatency = 0.0;
    for (int s = 1; s <= maxStages; ++s)
    {
        using OS = juce::dsp::Oversampling<float>;
        // Linear phase: no fractional-delay allpass; the fraction is padded at the oversampled rate.
        os[s - 1] = std::make_unique<OS> ((size_t) channels, (size_t) s, OS::filterHalfBandFIREquiripple, true, false);
        os[s - 1]->initProcessing ((size_t) maxBlock);
        maxLatency = juce::jmax (maxLatency, (double) os[s - 1]->getLatencyInSamples() + 1.0 / (double) (1 << s));
    }
    osLatency = (int) std::ceil (maxLatency);
    guardLength = juce::jmax (4, (int) std::round (fs * 0.0005));
    totalLatency = osLatency + guardLength;
    guardEnv.configure (guardLength, true, 1);
    guardEnv.setRelease ((float) (fs * 0.015), false);
    for (auto& d : guardDelay) d.setLength (guardLength);

    ceilMul.assign ((size_t) maxBlock, 1.0f);
    attackW.assign ((size_t) maxBlock, 0.0f);
    driveGain.reset (fs, 0.03);
    outGain.reset (fs, 0.03);
    configured = false;
    reset();
}

void RazorEngine::reset()
{
    for (auto& o : os)
        if (o != nullptr) o->reset();
    for (int c = 0; c < 2; ++c)
    {
        split[c].reset();
        adaa[c].reset();
        refHalf[c].reset();
        osPad[c].reset();
        dcRes[c] = 0.0f;
        guardDelay[c].reset();
    }
    guardEnv.reset();
    envFast = envSlow = weight = 0.0f;
    histCounter = 0;
    colIn = colOut = colTrans = colTransE = 0.0f;
    resEnergy = refEnergy = clipCount = sampleCount = 0.0;
    audSmooth = -120.0f;
}

juce::dsp::Oversampling<float>* RazorEngine::oversampler (int stages) const
{
    return stages <= 0 ? nullptr : os[juce::jlimit (1, maxStages, stages) - 1].get();
}

void RazorEngine::configure (const Params& p)
{
    const int stages = juce::jlimit (0, maxStages, effectiveStages (p));
    if (configured && stages == curStages)
        return;
    curStages = stages;
    const int factor = 1 << stages;

    double filterLatency = 0.0, adaaDelay = 0.0;
    if (auto* o = oversampler (stages))
    {
        o->reset();
        filterLatency = o->getLatencyInSamples();
        adaaDelay = 1.0;   // at the oversampled rate
    }
    const int pad = juce::jmax (0, (int) std::round ((osLatency - filterLatency) * factor - adaaDelay));
    for (int c = 0; c < 2; ++c)
    {
        osPad[c].setLength (pad);
        adaa[c].reset();
        refHalf[c].reset();
        split[c].reset();
        dcRes[c] = 0.0f;
    }
    splitHz = -1.0;
    histPeriod = juce::jmax (1, (int) std::round (fs * factor * 0.01));
    histCounter = 0;
    meters.oversamplingInUse = factor;
    configured = true;
}

//==============================================================================
void RazorEngine::process (juce::AudioBuffer<float>& main, const Params& p)
{
    const int n = main.getNumSamples();
    const int nc = juce::jmin (channels, main.getNumChannels());
    if (n <= 0 || nc <= 0)
        return;
    if (n > maxBlock)
    {
        for (int s = 0; s < n; s += maxBlock)
        {
            const int len = juce::jmin (maxBlock, n - s);
            juce::AudioBuffer<float> view (main.getArrayOfWritePointers(), main.getNumChannels(), s, len);
            process (view, p);
        }
        return;
    }

    configure (p);

    // Drive at the host rate.
    driveGain.setTargetValue (dbToGain (juce::jlimit (-24.0f, 36.0f, p.driveDb)));
    for (int i = 0; i < n; ++i)
    {
        const float gn = driveGain.getNextValue();
        for (int c = 0; c < nc; ++c)
            main.getWritePointer (c)[i] *= gn;
    }
    float inPeak = 0.0f;
    for (int c = 0; c < nc; ++c)
        inPeak = juce::jmax (inPeak, main.getMagnitude (c, 0, n));
    meters.inputPeak = juce::jmax (meters.inputPeak.load(), inPeak);

    detectTransients (main, nc, n, p);

    juce::dsp::AudioBlock<float> base = juce::dsp::AudioBlock<float> (main).getSubsetChannelBlock (0, (size_t) nc).getSubBlock (0, (size_t) n);
    if (auto* o = oversampler (curStages))
    {
        auto up = o->processSamplesUp (base);
        clipOversampled (up, p);
        o->processSamplesDown (base);
    }
    else
        clipOversampled (base, p);

    finish (main, nc, n, p);
}

void RazorEngine::detectTransients (const juce::AudioBuffer<float>& in, int nc, int n, const Params& p)
{
    const float speed = juce::jlimit (2.0f, 200.0f, p.speedMs);
    const float relFast = std::exp (-1.0f / (float) (0.004 * fs));
    const float atkSlow = 1.0f - std::exp (-1.0f / (float) (speed * 0.001 * fs));
    const float relSlow = 1.0f - std::exp (-1.0f / (float) (0.12 * fs));
    const float wUp = 1.0f - std::exp (-1.0f / (float) (0.0003 * fs));
    const float wDown = 1.0f - std::exp (-1.0f / (float) (speed * 0.001 * fs));
    const float tDb = juce::jlimit (0.0f, 12.0f, p.transientDb), bDb = juce::jlimit (0.0f, 12.0f, p.bodyDb);

    for (int i = 0; i < n; ++i)
    {
        float a = std::abs (in.getSample (0, i));
        if (nc > 1) a = std::max (a, std::abs (in.getSample (1, i)));
        envFast = std::max (a, envFast * relFast);
        envSlow += (envFast - envSlow) * (envFast > envSlow ? atkSlow : relSlow);
        // An attack: the fast envelope jumps well above the recent average (6 dB = full weight).
        float target = 0.0f;
        if (envFast > 1.0e-4f)
            target = juce::jlimit (0.0f, 1.0f, (envFast / (envSlow + 1.0e-9f) - 1.1f) / 0.9f);
        weight += (target - weight) * (target > weight ? wUp : wDown);
        attackW[(size_t) i] = weight;
        ceilMul[(size_t) i] = p.split ? dbToGain (-(weight * tDb + (1.0f - weight) * bDb)) : 1.0f;
    }
}

void RazorEngine::clipOversampled (juce::dsp::AudioBlock<float>& block, const Params& p)
{
    const int nc = (int) block.getNumChannels();
    const int n = (int) block.getNumSamples();
    const int factor = 1 << curStages;
    const double osRate = fs * factor;
    const bool useAdaa = curStages >= 1;
    const bool ms = p.stereo == Stereo::midSide && nc == 2;

    if (p.bands && std::abs (p.crossoverHz - splitHz) > 0.01)
    {
        split[0].set (p.crossoverHz, osRate);
        split[1].set (p.crossoverHz, osRate);
        splitHz = p.crossoverHz;
    }

    // Per-block targets, ramped across the block.
    const float ceilT = dbToGain (juce::jlimit (-24.0f, 0.0f, p.ceilingDb));
    const float shapeT = juce::jlimit (0.0f, 1.0f, p.shape), warmT = juce::jlimit (0.0f, 1.0f, p.warmth);
    const float lowT = dbToGain (juce::jlimit (-12.0f, 12.0f, p.lowDb)), highT = dbToGain (juce::jlimit (-12.0f, 12.0f, p.highDb));
    const float mixT = juce::jlimit (0.0f, 1.0f, p.mix);
    const float inv = 1.0f / (float) n;
    const float dC = (ceilT - prevCeiling) * inv, dS = (shapeT - prevShape) * inv, dW = (warmT - prevWarmth) * inv,
                dL = (lowT - prevLow) * inv, dH = (highT - prevHigh) * inv, dM = (mixT - prevMix) * inv;
    float ceil = prevCeiling, shp = prevShape, wrm = prevWarmth, lowG = prevLow, highG = prevHigh, mix = prevMix;
    const bool rampShape = std::abs (dS) > 0.0f || std::abs (dW) > 0.0f;

    Curve cv;
    cv.set (shp, wrm);
    const double dcCoeff = 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * 5.0 / osRate);
    const double decay = std::exp (-1.0 / (0.3 * osRate));
    float* ch[2] = { block.getChannelPointer (0), nc > 1 ? block.getChannelPointer (1) : nullptr };
    const int hostN = juce::jmax (1, n / factor);

    float blockIn = 0.0f, blockOut = 0.0f;
    double clipW = 0.0, clipAll = 0.0;
    for (int i = 0; i < n; ++i)
    {
        ceil += dC; shp += dS; wrm += dW; lowG += dL; highG += dH; mix += dM;
        if (rampShape) cv.set (shp, wrm);
        const int hi = juce::jmin (hostN - 1, i / factor);
        const double c = ceil * ceilMul[(size_t) hi];
        const float w = attackW[(size_t) hi];

        double v[2] = { ch[0][i], nc > 1 ? ch[1][i] : 0.0 };
        if (ms)
        {
            const double m = 0.5 * (v[0] + v[1]), s = 0.5 * (v[0] - v[1]);
            v[0] = m; v[1] = s;
        }

        double ref[2] {}, pre[2] {};
        for (int k = 0; k < nc; ++k)
        {
            if (p.bands)
            {
                double lo, hiBand;
                split[k].process (v[k], lo, hiBand);
                ref[k] = lo + hiBand;
                pre[k] = cv.clip (lo, c * lowG) + cv.clip (hiBand, c * highG);
            }
            else
                ref[k] = pre[k] = v[k];
        }

        double y[2] {}, refD[2] {};
        for (int k = 0; k < nc; ++k)
        {
            // M/S: the mid may use only what the side leaves free under the ceiling.
            double ck = c;
            if (ms && k == 0)
                ck = juce::jmax (0.05 * c, c - std::abs (pre[1]));
            if (useAdaa)
            {
                y[k] = adaa[k].process (pre[k], ck, cv);
                // The reference is delayed by the same one sample as the ADAA output.
                refD[k] = refHalf[k].process (ref[k]);
            }
            else
            {
                y[k] = pre[k] + cv.residual (pre[k], ck);
                refD[k] = ref[k];
            }
        }

        double out[2] {}, refOut[2] {}, wet[2] {}, rawRes[2] {};
        for (int k = 0; k < nc; ++k)
        {
            double res = y[k] - refD[k];
            rawRes[k] = res;
            // Warmth's asymmetry leaves DC in what it removes; without Warmth the residual is left alone
            // (a high-pass on it would shift the clipped peaks of a kick above the ceiling).
            dcRes[k] += (float) (((wrm > 0.0f ? res : 0.0) - dcRes[k]) * dcCoeff);
            res -= dcRes[k];
            wet[k] = refD[k] + res;
            out[k] = p.delta ? -mix * res : refD[k] + mix * res;
            refOut[k] = refD[k];
        }
        if (ms)
        {
            auto decode = [] (double* a) { const double l = a[0] + a[1], r = a[0] - a[1]; a[0] = l; a[1] = r; };
            decode (out); decode (refOut); decode (wet);
        }

        if (ms)
        {
            const double l = rawRes[0] + rawRes[1], r = rawRes[0] - rawRes[1];
            rawRes[0] = l; rawRes[1] = r;
        }
        for (int k = 0; k < nc; ++k)
        {
            const float aIn = (float) std::abs (refOut[k]), aOut = (float) std::abs (wet[k]);
            const double res = wet[k] - refOut[k];
            resEnergy = resEnergy * decay + res * res;
            refEnergy = refEnergy * decay + refOut[k] * refOut[k];
            const bool clipping = std::abs (rawRes[k]) > 1.0e-4 * c;
            clipCount = clipCount * decay + (clipping ? 1.0 : 0.0);
            sampleCount = sampleCount * decay + 1.0;
            colIn = std::max (colIn, aIn);
            colOut = std::max (colOut, aOut);
            blockIn = std::max (blockIn, aIn);
            blockOut = std::max (blockOut, aOut);
            if (clipping)
            {
                // Where the clipping fell: weight each removed bit by the attack detector.
                const double e = rawRes[k] * rawRes[k];
                clipW += w * e;
                clipAll += e;
                if (e > colTransE) { colTransE = (float) e; colTrans = w; }
            }
            ch[k][i] = osPad[k].process ((float) out[k]);
        }

        if (++histCounter >= histPeriod)
        {
            histCounter = 0;
            const int wr = (meters.historyWrite.load() + 1) % Meters::historySize;
            meters.histIn[(size_t) wr] = colIn;
            meters.histOut[(size_t) wr] = colOut;
            meters.histClip[(size_t) wr] = colIn > colOut && colOut > 1.0e-6f ? gainToDb (colIn / colOut) : 0.0f;
            meters.histTrans[(size_t) wr] = colTrans;
            meters.historyWrite = wr;
            colIn = colOut = colTrans = colTransE = 0.0f;
        }
    }
    prevCeiling = ceilT; prevShape = shapeT; prevWarmth = warmT; prevLow = lowT; prevHigh = highT; prevMix = mixT;

    // Clip depth: how far the block's peak was brought down.
    meters.clipDb = blockIn > blockOut && blockOut > 1.0e-6f ? gainToDb (blockIn / blockOut) : 0.0f;
    if (clipAll > 0.0)
        meters.transientShare = (float) (0.8 * meters.transientShare.load() + 0.2 * clipW / clipAll);
    const float aud = refEnergy > 1.0e-9 ? (float) (10.0 * std::log10 (std::max (resEnergy, 1.0e-14) / refEnergy)) : -120.0f;
    audSmooth = juce::jlimit (-120.0f, 0.0f, aud);
    meters.audibilityDb = audSmooth;
    meters.clippedPercent = sampleCount > 0.0 ? (float) (100.0 * clipCount / sampleCount) : 0.0f;
}

void RazorEngine::finish (juce::AudioBuffer<float>& main, int nc, int n, const Params& p)
{
    const float ceil = dbToGain (juce::jlimit (-24.0f, 0.0f, p.ceilingDb));
    const bool guard = p.lock && ! p.delta;
    outGain.setTargetValue (p.levelMatch && ! p.delta ? dbToGain (-juce::jlimit (-24.0f, 36.0f, p.driveDb)) : 1.0f);
    float outPeak = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        float v[2] {}, req = 0.0f;
        // Level Match before the Lock guard, so with Lock on it can never lift the output over the ceiling.
        const float og = outGain.getNextValue();
        for (int c = 0; c < nc; ++c)
        {
            v[c] = main.getSample (c, i) * og;
            if (guard && std::abs (v[c]) > ceil)
                req = std::max (req, gainToDb (std::abs (v[c]) / ceil) + 0.002f);
        }
        const float gr = guardEnv.process (req);
        const float gn = gr > 0.0f ? dbToGain (-gr) : 1.0f;
        for (int c = 0; c < nc; ++c)
        {
            float y = guardDelay[c].process (v[c]);
            if (p.delta)
                y = juce::jlimit (-1.0f, 1.0f, y);
            else if (guard)
                y = juce::jlimit (-ceil, ceil, y * gn);   // the clamp only catches rounding
            outPeak = std::max (outPeak, std::abs (y));
            main.setSample (c, i, y);
        }
    }
    meters.outputPeak = juce::jmax (meters.outputPeak.load(), outPeak);
}
