#include "FdnReverb.h"

namespace
{
    // Line lengths between the mode's shortest and longest line. The spacing is deliberately
    // irregular (no common steps), so the lines' resonances never line up into a metallic ring.
    constexpr float lineRatios[16] = { 0.000f, 0.061f, 0.127f, 0.181f, 0.249f, 0.307f, 0.373f, 0.431f,
                                       0.503f, 0.569f, 0.617f, 0.691f, 0.757f, 0.829f, 0.907f, 1.000f };
    // Allpass diffuser inside each line, in ms at size 1 (coprime-ish, 1.3 to 8.9 ms).
    // Two allpass diffusers inside each line, in ms for the Hall (scaled with the mode's line lengths).
    constexpr float loopDiffMs[16]  = { 1.31f, 4.73f, 2.17f, 6.91f, 3.07f, 8.93f, 1.73f, 5.59f,
                                        2.63f, 7.79f, 3.71f, 6.29f, 1.97f, 5.17f, 4.13f, 8.39f };
    constexpr float loopDiffMs2[16] = { 13.7f, 9.71f, 17.3f, 11.9f, 19.1f, 10.3f, 15.7f, 12.7f,
                                        18.1f, 9.13f, 14.3f, 16.9f, 10.9f, 19.9f, 11.3f, 15.1f };
    // The two input diffuser chains use different lengths, so even a mono source enters the
    // tank as two unrelated signals.
    constexpr float diffuserMs[2][4] = { { 4.77f, 3.59f, 12.73f, 9.31f }, { 5.29f, 3.13f, 11.87f, 10.09f } };
    constexpr float bloomMs[4]    = { 41.3f, 67.9f, 89.1f, 113.7f };
    constexpr float earlyTaps[6]  = { 0.11f, 0.23f, 0.37f, 0.52f, 0.71f, 0.93f };
    constexpr float earlyGains[6] = { 0.85f, -0.70f, 0.62f, -0.52f, 0.41f, -0.30f };

    // Signs of row k of the 16-point Hadamard matrix. Two different rows are orthogonal, so
    // outputs (or inputs) built from them share no correlation.
    constexpr float hsign (int row, int col)
    {
        int bits = row & col, parity = 0;
        while (bits != 0) { parity ^= bits & 1; bits >>= 1; }
        return parity != 0 ? -1.0f : 1.0f;
    }
    constexpr int rowLeft = 6, rowRight = 11, rowInject = 13;

    // In-place 16-point fast Hadamard transform, normalised (energy preserving).
    inline void hadamard16 (float* x)
    {
        for (int h = 1; h < 16; h <<= 1)
            for (int i = 0; i < 16; i += h << 1)
                for (int j = i; j < i + h; ++j)
                {
                    const float a = x[j], b = x[j + h];
                    x[j] = a + b;
                    x[j + h] = a - b;
                }
        for (int i = 0; i < 16; ++i) x[i] *= 0.25f;
    }

    struct EraVoice
    {
        float maxHighCut, highCutScale;  // bandwidth of the era's hardware
        float dampScale;                 // extra high damping in the tank
        float diffScale;                 // diffusion: low = grainy, separate echoes
        float modScale;                  // movement
        float drive;                     // saturation inside the tank
        float bassMult;                  // low frequencies decay this much longer
        float presence;                  // 60s speaker/mic mid lift
        float outLowpassHz;              // a second output pole (0 = off)
        float randomMod;                 // share of the movement that drifts randomly instead of a sine
        bool tapeSend, wander, converter;
    };

    constexpr EraVoice eras[5] = {
        //  maxHC   hcScale damp  diff  mod   drive bass  pres  outLP    rand   tape   wander conv
        {  6500.0f, 1.00f, 1.15f, 0.90f, 0.0f, 0.30f, 1.00f, 0.45f,  8000.0f, 0.0f, true,  false, false },  // 60s
        {  5000.0f, 1.00f, 1.50f, 0.85f, 0.5f, 0.55f, 1.10f, 0.00f,  6000.0f, 0.6f, false, false, false },  // 70s
        { 11000.0f, 1.00f, 1.00f, 1.00f, 2.0f, 0.00f, 1.00f, 0.00f, 10500.0f, 0.3f, false, false, true  },  // 80s
        { 20000.0f, 1.80f, 0.70f, 1.15f, 2.2f, 0.00f, 1.60f, 0.00f,     0.0f, 0.0f, false, true,  false },  // 90s
        { 20000.0f, 1.00f, 1.00f, 1.00f, 1.0f, 0.00f, 1.00f, 0.00f,     0.0f, 0.7f, false, false, false },  // Now
    };
}

FdnReverb::ModeShape FdnReverb::shapeFor (int mode)
{
    switch (mode)
    {
        case 1:  return { 9.0f,  38.0f, 1.10f, 0.6f, 0.00f, 12.0f, 0.0f, 0.6f };  // Plate: dense, bright, no early
        case 2:  return { 7.0f,  33.0f, 0.80f, 0.7f, 0.55f, 18.0f, 0.0f, 1.3f };  // Room
        case 3:  return { 13.0f, 47.0f, 0.90f, 0.7f, 0.45f, 32.0f, 0.0f, 1.1f };  // Chamber
        case 4:  return { 31.0f, 97.0f, 1.00f, 1.0f, 0.10f, 40.0f, 1.0f, 1.0f };  // Bloom: slow swell
        case 5:  return { 53.0f, 151.0f, 1.20f, 2.2f, 0.00f, 40.0f, 0.7f, 0.9f }; // Cloud: huge, drifting
        default: return { 29.0f, 89.0f, 1.00f, 1.0f, 0.25f, 45.0f, 0.0f, 1.0f };  // Hall
    }
}

void FdnReverb::prepare (float newSampleRate)
{
    sampleRate = newSampleRate;
    const auto ms = [this] (float m) { return (int) (m * 0.001f * sampleRate) + 64; };

    for (auto& d : preDelay) d.setMaxSamples (ms (510.0f));
    early.setMaxSamples (ms (60.0f));
    for (int ch = 0; ch < 2; ++ch)
    {
        for (int d = 0; d < numDiffusers; ++d) diffuser[ch][d].line.setMaxSamples (ms (diffuserMs[ch][d] * 1.6f + 4.0f));
        for (int b = 0; b < numBloom; ++b)     bloomChain[ch][b].line.setMaxSamples (ms (bloomMs[b] * 1.2f + 4.0f));
    }
    for (auto& l : lines) l.setMaxSamples (ms (151.0f * 1.25f + 12.0f));
    for (auto& a : loopDiffuser)  a.line.setMaxSamples (ms (8.93f * 1.75f + 4.0f));
    for (auto& a : loopDiffuser2) a.line.setMaxSamples (ms (19.9f * 1.75f + 4.0f));

    level.reset ((double) sampleRate, 0.05);
    for (int i = 0; i < numLines; ++i)
        lfoPhase[i] = lumen::twoPi * (float) i / (float) numLines;
    reset ({});
}

void FdnReverb::reset (const ReverbParams&)
{
    for (auto& d : preDelay) d.clear();
    early.clear();
    for (int ch = 0; ch < 2; ++ch)
    {
        for (auto& d : diffuser[ch]) d.line.clear();
        for (auto& b : bloomChain[ch]) b.line.clear();
        for (auto* f : { &inHi[ch], &inLo[ch], &outTone[ch], &outTone2[ch], &sendHp[ch], &sendLp[ch], &presHp[ch], &presLp[ch] })
            f->reset();
        held[ch] = 0.0f;
        imageA[ch].reset(); imageB[ch].reset(); imageC[ch].reset();
    }
    for (int i = 0; i < numLines; ++i)
    {
        lines[i].clear();
        loopDiffuser[i].line.clear();
        loopDiffuser2[i].line.clear();
        damp[i].reset(); lowDamp[i].reset(); bassSplit[i].reset();
        wander[i] = wanderTarget[i] = 0.0f;
        drift[i].seed (0x9E3779B9u * (uint32_t) (i + 1));   // same movement after every reset
    }
    holdPhase = 0.0f;
    rangeEnv = 0.0f;
    started = false;
}

void FdnReverb::process (float* L, float* R, int n, const ReverbParams& p)
{
    const auto shape = shapeFor (juce::jlimit (0, 5, p.mode));
    const auto& era = eras[juce::jlimit (0, 4, p.era)];

    if (! started)
    {
        level.setCurrentAndTargetValue (p.levelGain);
        started = true;
    }

    const float highCut = juce::jmin (era.maxHighCut, p.highCutHz * era.highCutScale);
    const float scale = 0.25f + 0.75f * p.size;
    float len[numLines], apLen[numLines];
    const float apScale = std::sqrt (shape.maxMs / 89.0f) * (0.5f + 0.5f * scale) * 0.001f * sampleRate;
    for (int i = 0; i < numLines; ++i)
    {
        len[i] = (shape.minMs + lineRatios[i] * (shape.maxMs - shape.minMs)) * scale * 0.001f * sampleRate;
        loopDiffuser[i].delaySamples = std::round (loopDiffMs[i] * apScale);
        loopDiffuser2[i].delaySamples = std::round (loopDiffMs2[i] * apScale);
        apLen[i] = loopDiffuser[i].delaySamples + loopDiffuser2[i].delaySamples;
    }

    // Per-line feedback gain for the requested RT60: g = 10^(-3 * path / (fs * T60)).
    // The path is the line plus its allpasses (an allpass's average delay is its length).
    const float t60 = juce::jlimit (0.2f, 20.0f, p.decaySeconds) * (p.mode == 5 ? 1.3f : 1.0f);
    float fbGain[numLines], fbGainLow[numLines];
    for (int i = 0; i < numLines; ++i)
    {
        const float path = len[i] + apLen[i];
        fbGain[i] = std::pow (10.0f, -3.0f * path / (sampleRate * t60));
        fbGainLow[i] = std::pow (10.0f, -3.0f * path / (sampleRate * t60 * era.bassMult));
        bassSplit[i].setCutoff (280.0f, sampleRate);
    }

    const float lineHighCut = juce::jlimit (800.0f, 20000.0f, highCut / (shape.damping * era.dampScale));
    for (int i = 0; i < numLines; ++i)
    {
        damp[i].setCutoff (lineHighCut, sampleRate);
        lowDamp[i].setCutoff (juce::jmax (20.0f, p.lowCutHz * 0.5f), sampleRate);
    }
    for (int ch = 0; ch < 2; ++ch)
    {
        inHi[ch].setCutoff (highCut, sampleRate);
        inLo[ch].setCutoff (p.lowCutHz, sampleRate);
        outTone[ch].setCutoff (highCut, sampleRate);
        outTone2[ch].setCutoff (era.outLowpassHz > 0.0f ? era.outLowpassHz : 20000.0f, sampleRate);
        sendHp[ch].setCutoff (juce::jmax (p.lowCutHz, 320.0f), sampleRate);   // console send bass cut
        sendLp[ch].setCutoff (9000.0f, sampleRate);
        presHp[ch].setCutoff (700.0f, sampleRate);                             // speaker/mic presence band
        presLp[ch].setCutoff (3200.0f, sampleRate);
        for (auto* f : { &imageA[ch], &imageB[ch], &imageC[ch] })
            f->setCutoff (juce::jmin (11000.0f, sampleRate * 0.3f), sampleRate);
    }
    // 90s wander: a new random target per line every ~40 ms, glided smoothly.
    const int wanderPeriod = juce::jmax (1, (int) (0.04f * sampleRate / juce::jmax (0.2f, p.modRateHz)));
    const float wanderGlide = 1.0f - std::exp (-1.0f / (0.12f * sampleRate / juce::jmax (0.2f, p.modRateHz)));
    // 80s converter: 12 bits at about 31 kHz, with gain ranging like the hardware: the 12-bit step
    // follows the signal level, so the tail fades into soft grit instead of breaking up into
    // stepped, gated quantisation at the end.
    const float holdInc = juce::jmin (1.0f, 31250.0f / sampleRate);
    constexpr float quant = 2048.0f;
    const float rangeRelease = std::exp (-1.0f / (0.05f * sampleRate));

    const float diff = juce::jlimit (0.0f, 0.78f, p.diffusion * 0.75f * shape.diffusionScale * era.diffScale);
    const float loopDiff = juce::jlimit (0.0f, 0.62f, 0.2f + 0.45f * p.diffusion * shape.diffusionScale * era.diffScale);
    const float bloomG = 0.62f * shape.bloom;
    const float modSamples = p.modDepth * shape.modScale * era.modScale * 0.0012f * sampleRate;
    const float lfoInc = lumen::twoPi * p.modRateHz / sampleRate;
    const float driftRate = juce::jmax (0.05f, p.modRateHz);
    const float preSamples = juce::jmax (1.0f, p.preDelayMs * 0.001f * sampleRate);
    const float earlySpread = shape.earlyMs * scale * 0.001f * sampleRate;
    constexpr float injectGain = 0.35f * 0.7071f;   // 16 lines share the input that 8 lines used to
    constexpr float tapGain = 0.42f;                // each channel now hears all 16 lines

    for (int ch = 0; ch < 2; ++ch)
    {
        for (int d = 0; d < numDiffusers; ++d)
            diffuser[ch][d].delaySamples = diffuserMs[ch][d] * (0.6f + 0.4f * scale) * 0.001f * sampleRate;
        for (int b = 0; b < numBloom; ++b)
            bloomChain[ch][b].delaySamples = bloomMs[b] * (ch == 0 ? 1.0f : 1.07f) * (0.5f + 0.5f * scale) * 0.001f * sampleRate;
    }

    level.setTargetValue (p.levelGain);

    for (int s = 0; s < n; ++s)
    {
        const float dryL = L[s];
        const float dryR = R ? R[s] : dryL;

        // Both channels are pre-delayed (the stereo part of the input used to skip the pre-delay).
        preDelay[0].push (dryL);
        preDelay[1].push (dryR);
        float x[2] = { preDelay[0].readInt ((int) preSamples), preDelay[1].readInt ((int) preSamples) };
        for (int ch = 0; ch < 2; ++ch)
        {
            float v = inLo[ch].highpass (inHi[ch].lowpass (x[ch]));
            if (era.tapeSend)
                v = lumen::softClip (sendLp[ch].lowpass (sendHp[ch].highpass (v)) * 1.6f) * 0.75f;
            for (int d = 0; d < numDiffusers; ++d)
                v = diffuser[ch][d].process (v, diff);
            if (shape.bloom > 0.0f)
            {
                float b = v;
                for (int k = 0; k < numBloom; ++k)
                    b = bloomChain[ch][k].process (b, bloomG);
                v = v * (1.0f - shape.bloom) + b * shape.bloom;
            }
            x[ch] = v;
        }

        early.push (0.5f * (x[0] + x[1]));
        float erL = 0.0f, erR = 0.0f;
        if (shape.earlyLevel > 0.0f)
            for (int t = 0; t < numEarly; ++t)
            {
                const float tap = early.readLinear (1.0f + earlyTaps[t] * earlySpread) * earlyGains[t];
                if (t & 1) erR += tap; else erL += tap;
            }

        if (era.wander && ++wanderCounter >= wanderPeriod)
        {
            wanderCounter = 0;
            for (int i = 0; i < numLines; ++i)
                wanderTarget[i] = rng.nextBipolar();
        }
        float out[numLines];
        for (int i = 0; i < numLines; ++i)
        {
            float lfo = std::sin (lfoPhase[i]);
            if (era.wander)
            {
                wander[i] += wanderGlide * (wanderTarget[i] - wander[i]);
                lfo = 0.35f * lfo + 0.9f * wander[i];
            }
            else if (era.randomMod > 0.0f)
            {
                // Mostly slow random drift: a pure sine on every line repeats audibly (a "machine" wobble).
                const float d = drift[i].next (driftRate * (0.7f + 0.04f * (float) i), sampleRate);
                lfo += era.randomMod * (1.3f * d - lfo);
            }
            const float mod = lfo * modSamples * (0.6f + 0.4f * lineRatios[i]);
            lfoPhase[i] += lfoInc * (0.85f + 0.025f * (float) i);
            if (lfoPhase[i] > lumen::twoPi) lfoPhase[i] -= lumen::twoPi;
            // Cubic reads: a moving linear read dulls and roughens the highs as it moves.
            out[i] = lines[i].readCubic (juce::jmax (4.0f, len[i] + mod));
        }

        float mixv[numLines];
        for (int i = 0; i < numLines; ++i)
        {
            float v = damp[i].lowpass (out[i]);
            v = lowDamp[i].highpass (v);
            if (era.drive > 0.0f) v = lumen::softClip (v * (1.0f + era.drive)) / (1.0f + era.drive);
            if (era.bassMult > 1.0f)
            {
                const float lo = bassSplit[i].lowpass (v);
                mixv[i] = lo * fbGainLow[i] + (v - lo) * fbGain[i];
            }
            else
                mixv[i] = v * fbGain[i];
        }
        hadamard16 (mixv);

        for (int i = 0; i < numLines; ++i)
        {
            const float inj = ((i & 1) ? x[1] : x[0]) * hsign (rowInject, i);
            float v = mixv[i] + inj * injectGain;
            v = loopDiffuser2[i].process (loopDiffuser[i].process (v, loopDiff), loopDiff);
            if (std::abs (v) > 1.0f) v = std::copysign (1.0f + lumen::softClip (std::abs (v) - 1.0f), v);
            lines[i].push (v);
        }

        // Each channel hears every line, through two orthogonal sign patterns: twice the echo
        // density per channel, and left and right stay uncorrelated.
        float sumL = 0.0f, sumR = 0.0f;
        for (int i = 0; i < numLines; ++i)
        {
            sumL += out[i] * hsign (rowLeft, i);
            sumR += out[i] * hsign (rowRight, i);
        }
        float wet[2] = { sumL * tapGain + erL * shape.earlyLevel,
                         sumR * tapGain + erR * shape.earlyLevel };
        for (int ch = 0; ch < 2; ++ch)
        {
            float v = outTone[ch].lowpass (wet[ch]);
            if (era.outLowpassHz > 0.0f) v = outTone2[ch].lowpass (v);
            if (era.presence > 0.0f) v += era.presence * presLp[ch].lowpass (presHp[ch].highpass (v));
            wet[ch] = v;
        }
        if (era.converter)
        {
            const float peak = juce::jmax (std::abs (wet[0]), std::abs (wet[1]));
            rangeEnv = peak > rangeEnv ? peak : rangeEnv * rangeRelease;
            holdPhase += holdInc;
            if (holdPhase >= 1.0f)
            {
                holdPhase -= 1.0f;
                // Gain range: the next power of two above the level, over 48 dB.
                const float range = std::exp2 (juce::jlimit (-8.0f, 0.0f, std::ceil (std::log2 (rangeEnv + 1.0e-9f))));
                for (int ch = 0; ch < 2; ++ch)
                    held[ch] = std::round (juce::jlimit (-1.0f, 1.0f, wet[ch] / range) * quant) / quant * range;
            }
            for (int ch = 0; ch < 2; ++ch)
                wet[ch] = imageC[ch].lowpass (imageB[ch].lowpass (imageA[ch].lowpass (held[ch])));
        }

        const float g = level.getNextValue();
        L[s] = wet[0] * g;
        if (R) R[s] = wet[1] * g;
    }
}
