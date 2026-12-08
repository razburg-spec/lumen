#include "KeelEngine.h"

namespace
{
    constexpr double pi = 3.14159265358979323846;

    inline float coeff (double fs, double ms) { return (float) std::exp (-1.0 / (fs * ms * 0.001)); }
    inline float dbToGain (float db) { return std::pow (10.0f, db / 20.0f); }
}

//==============================================================================
void KeelEngine::Biquad::setLowPass (double rate, double f, double q)
{
    const double w = 2.0 * pi * f / rate, c = std::cos (w), a = std::sin (w) / (2.0 * q), n = 1.0 / (1.0 + a);
    b0 = (1.0 - c) * 0.5 * n; b1 = (1.0 - c) * n; b2 = b0; a1 = -2.0 * c * n; a2 = (1.0 - a) * n;
}

void KeelEngine::Biquad::setHighPass (double rate, double f, double q)
{
    const double w = 2.0 * pi * f / rate, c = std::cos (w), a = std::sin (w) / (2.0 * q), n = 1.0 / (1.0 + a);
    b0 = (1.0 + c) * 0.5 * n; b1 = -(1.0 + c) * n; b2 = b0; a1 = -2.0 * c * n; a2 = (1.0 - a) * n;
}

void KeelEngine::Biquad::setBandPass (double rate, double f, double q)
{
    const double w = 2.0 * pi * f / rate, c = std::cos (w), a = std::sin (w) / (2.0 * q), n = 1.0 / (1.0 + a);
    b0 = a * n; b1 = 0.0; b2 = -a * n; a1 = -2.0 * c * n; a2 = (1.0 - a) * n;
}

void KeelEngine::Biquad::setPeak (double rate, double f, double q, double gainDb)
{
    const double A = std::pow (10.0, gainDb / 40.0), w = 2.0 * pi * f / rate, c = std::cos (w), a = std::sin (w) / (2.0 * q);
    const double n = 1.0 / (1.0 + a / A);
    b0 = (1.0 + a * A) * n; b1 = -2.0 * c * n; b2 = (1.0 - a * A) * n; a1 = b1; a2 = (1.0 - a / A) * n;
}

void KeelEngine::Split::retune (double rate, double f)
{
    // Keep the filter state, only change the coefficients (no click when the crossover moves).
    Biquad lp, hp;
    lp.setLowPass (rate, f, 0.7071);
    hp.setHighPass (rate, f, 0.7071);
    for (auto* b : { &lp1, &lp2 }) { b->b0 = lp.b0; b->b1 = lp.b1; b->b2 = lp.b2; b->a1 = lp.a1; b->a2 = lp.a2; }
    for (auto* b : { &hp1, &hp2 }) { b->b0 = hp.b0; b->b1 = hp.b1; b->b2 = hp.b2; b->a1 = hp.a1; b->a2 = hp.a2; }
}

//==============================================================================
float KeelEngine::roleGainDb (const Params& p, int role)
{
    const float tilt = juce::jlimit (-100.0f, 100.0f, p.balance) / 100.0f * balanceRangeDb;
    return role == KeelLink::bass ? p.bassDb + tilt : p.kickDb - tilt;
}

float KeelEngine::ownGainDb (const Params& p) { return roleGainDb (p, p.role); }

void KeelEngine::prepare (double sampleRate, int maxBlockSize, int numChannels)
{
    fs = sampleRate;
    maxBlock = juce::jmax (16, maxBlockSize);
    channels = juce::jlimit (1, 2, numChannels);

    kickLookahead = juce::roundToInt (0.003 * fs);    // the bass starts making room 3 ms before the kick
    punchLookahead = juce::roundToInt (0.001 * fs);
    // L >= block + kick lookahead: the kick written in the previous block covers everything the bass
    // needs now, in whatever order the host runs the two tracks.
    lookahead = maxBlock + kickLookahead;

    delaySize = juce::nextPowerOfTwo (lookahead + maxBlock + 4);
    delay.assign ((size_t) channels, std::vector<float> ((size_t) delaySize, 0.0f));
    partnerAhead.assign ((size_t) maxBlock, 0.0f);
    partnerNow.assign ((size_t) maxBlock, 0.0f);

    gainSmooth.reset (fs, 0.03);
    subGainSmooth.reset (fs, 0.05);
    invertSmooth.reset (fs, 0.01);

    splitHz = monoSplitHz = 0.0f;
    for (int b = 0; b < KeelLink::numBands; ++b)
    {
        kickBand[(size_t) b].setBandPass (fs, bandHz (b), 4.32);
        bassBand[(size_t) b].setBandPass (fs, bandHz (b), 4.32);
        for (auto& eq : carveEq)
            eq[(size_t) b].setPeak (fs, bandHz (b), 4.32, 0.0);
    }
    kickSub.set (fs, 120.0);
    bassSub.set (fs, 120.0);
    reset();
}

void KeelEngine::reset()
{
    for (auto& d : delay) std::fill (d.begin(), d.end(), 0.0f);
    delayWrite = 0;
    for (auto& s : split) s.clear();
    for (auto& s : mono) s.clear();
    for (auto& b : kickBand) b.clear();
    for (auto& b : bassBand) b.clear();
    for (auto& eq : carveEq) for (auto& b : eq) b.clear();
    kickEnv.fill (0.0f); bassEnv.fill (0.0f); reduction.fill (0.0f);
    kickPeak = bassPeak = 0.0f;
    carveCountdown = 0;
    kickSub.clear(); bassSub.clear();
    xy = xx = yy = 0.0;
    fastEnv = slowEnv = 0.0f;
    gainSmooth.setCurrentAndTargetValue (1.0f);
    subGainSmooth.setCurrentAndTargetValue (1.0f);
    invertSmooth.setCurrentAndTargetValue (1.0f);
}

void KeelEngine::updateCarveFilters (int numCh)
{
    for (int b = 0; b < KeelLink::numBands; ++b)
    {
        const double g = -(double) reduction[(size_t) b];
        for (int ch = 0; ch < numCh; ++ch)
        {
            auto& f = carveEq[(size_t) ch][(size_t) b];
            const double z1 = f.z1, z2 = f.z2;
            f.setPeak (fs, bandHz (b), 4.32, g);
            f.z1 = z1; f.z2 = z2;
        }
    }
}

//==============================================================================
void KeelEngine::process (juce::AudioBuffer<float>& buffer, juce::int64 timelinePos, bool playing, const Params& p)
{
    const int numCh = juce::jmin (channels, buffer.getNumChannels());
    const int total = buffer.getNumSamples();
    const bool isBass = p.role == KeelLink::bass;
    const float ownGain = dbToGain (ownGainDb (p));

    member.announce (p.pair, p.role, fs, ownGain);
    const bool linkOn = playing && p.pair > 0 && member.valid();
    auto& me = member.valid() ? member.slot() : KeelLink::table().slots[0];

    // Coefficients that follow parameters (per block).
    const float xover = juce::jlimit (40.0f, 200.0f, p.crossoverHz);
    if (std::abs (xover - splitHz) > 0.01f)
    {
        for (auto& s : split) { if (splitHz <= 0.0f) s.set (fs, xover); else s.retune (fs, xover); }
        splitHz = xover;
    }
    const bool monoOn = isBass && p.monoHz > 20.5f;
    if (monoOn && std::abs (p.monoHz - monoSplitHz) > 0.01f)
    {
        for (auto& s : mono) { if (monoSplitHz <= 0.0f) s.set (fs, p.monoHz); else s.retune (fs, p.monoHz); }
        monoSplitHz = p.monoHz;
    }

    const bool stepsBack = p.subOwner != 1 && (p.subOwner == 0) == isBass;   // the owner is the other one
    gainSmooth.setTargetValue (ownGain);
    subGainSmooth.setTargetValue (stepsBack ? dbToGain (-p.subDepthDb) : 1.0f);
    invertSmooth.setTargetValue (isBass && p.bassInvert ? -1.0f : 1.0f);

    const float punch = juce::jlimit (0.0f, 1.0f, p.punch);
    const float carve = juce::jlimit (0.0f, 1.0f, p.carve);
    const float kickAtt = coeff (fs, 0.5), kickRel = coeff (fs, 160.0 - 125.0 * punch);
    const float bassAtt = coeff (fs, 5.0), bassRel = coeff (fs, 60.0);
    const float peakDecay = coeff (fs, 1500.0);
    const float fastAtt = coeff (fs, 0.3), fastRel = coeff (fs, 20.0), slowAtt = coeff (fs, 12.0), slowRel = coeff (fs, 120.0);
    const float corrDecay = coeff (fs, 2000.0);

    int found = 0;
    float blockCut = 0.0f;

    for (int start = 0; start < total; start += maxBlock)
    {
        const int n = juce::jmin (maxBlock, total - start);
        const juce::int64 pos = timelinePos + start;

        // 1. Publish my raw input (mono) at its timeline position.
        if (linkOn)
            for (int i = 0; i < n; ++i)
            {
                float m = 0.0f;
                for (int ch = 0; ch < numCh; ++ch) m += buffer.getSample (ch, start + i);
                me.input.write (pos + i, m / (float) numCh);
            }

        // 2. The kick(s) as the bass sees them: source time pos - L + i, and kickLookahead ahead.
        bool havePartner = false;
        if (isBass)
        {
            std::fill (partnerAhead.begin(), partnerAhead.begin() + n, 0.0f);
            std::fill (partnerNow.begin(), partnerNow.begin() + n, 0.0f);
            if (linkOn)
                found = member.forEachPartner (p.pair, p.role, fs, [&] (const KeelLink::Slot& s)
                {
                    const float g = s.gain.load (std::memory_order_relaxed);
                    const auto base = pos - lookahead;
                    for (int i = 0; i < n; ++i)
                    {
                        partnerAhead[(size_t) i] += g * s.input.read (base + i + kickLookahead);
                        partnerNow[(size_t) i] += g * s.input.read (base + i);
                    }
                });
            havePartner = found > 0;
        }
        else if (linkOn)
        {
            found = member.forEachPartner (p.pair, p.role, fs, [] (const KeelLink::Slot&) {});
        }

        // 3. Per sample, on my own audio delayed by L.
        for (int i = 0; i < n; ++i)
        {
            float x[2] = { 0.0f, 0.0f };
            for (int ch = 0; ch < numCh; ++ch)
            {
                auto& d = delay[(size_t) ch];
                d[(size_t) delayWrite] = buffer.getSample (ch, start + i);
                x[ch] = d[(size_t) ((delayWrite - lookahead) & (delaySize - 1))];
            }
            const float dry[2] = { x[0], x[1] };
            const float dryMono = (numCh == 2 ? 0.5f * (x[0] + x[1]) : x[0]);

            const float g = gainSmooth.getNextValue();
            const float subG = subGainSmooth.getNextValue();
            const float inv = invertSmooth.getNextValue();

            float monoIn = 0.0f;
            for (int ch = 0; ch < numCh; ++ch)
            {
                float lo, hi;
                split[(size_t) ch].process (x[ch] * g, lo, hi);
                x[ch] = (lo * subG + hi) * inv;
                monoIn += x[ch];
            }
            monoIn /= (float) numCh;

            if (isBass)
            {
                // Carve detection: kick bands (watched kickLookahead early) against the bass bands.
                if (havePartner && carve > 0.0f)
                {
                    const float k = partnerAhead[(size_t) i];
                    float maxEnv = 0.0f, maxBass = 0.0f;
                    for (int b = 0; b < KeelLink::numBands; ++b)
                    {
                        const float kb = kickBand[(size_t) b].process (k);
                        const float bb = bassBand[(size_t) b].process (monoIn);
                        auto& ke = kickEnv[(size_t) b];
                        auto& be = bassEnv[(size_t) b];
                        const float kp = kb * kb, bp = bb * bb;
                        ke = kp > ke ? kp + (ke - kp) * kickAtt : kp + (ke - kp) * kickRel;
                        be = bp > be ? bp + (be - bp) * bassAtt : bp + (be - bp) * bassRel;
                        maxEnv = juce::jmax (maxEnv, ke);
                        maxBass = juce::jmax (maxBass, be);
                    }
                    kickPeak = juce::jmax (maxEnv, kickPeak * peakDecay);
                    bassPeak = juce::jmax (maxBass, bassPeak * peakDecay);
                }
                else
                {
                    for (int b = 0; b < KeelLink::numBands; ++b)
                    {
                        kickEnv[(size_t) b] *= kickRel;
                        bassEnv[(size_t) b] *= bassRel;
                    }
                }

                if (--carveCountdown <= 0)
                {
                    carveCountdown = carveStep;
                    for (int b = 0; b < KeelLink::numBands; ++b)
                    {
                        const float ke = kickEnv[(size_t) b], be = bassEnv[(size_t) b];
                        // Overlap: how strongly the kick sounds in this band (against its loudest band),
                        // times how strongly the bass sounds there (against its loudest band). A bass note
                        // clear of the kick's body is barely touched.
                        float kn = std::sqrt (ke / (kickPeak + 1.0e-12f));
                        kn = juce::jlimit (0.0f, 1.0f, (kn - 0.1f) / 0.9f);
                        float bn = std::sqrt (be / (bassPeak + 1.0e-12f));
                        bn = juce::jlimit (0.0f, 1.0f, (bn - 0.1f) / 0.9f);
                        // A bass far below the kick in that band does not need to move.
                        const float audible = be / (be + 0.05f * ke + 1.0e-12f);
                        const float overlap = juce::jmin (1.0f, 1.5f * kn * bn * audible);
                        float red = maxCarveDb * carve * overlap;
                        if (! havePartner || carve <= 0.0f) red = 0.0f;
                        auto& r = reduction[(size_t) b];
                        r = red > r ? red : r + (red - r) * 0.25f;   // fall back quickly but without a click
                        if (r < 0.01f) r = 0.0f;
                    }
                    updateCarveFilters (numCh);
                }

                float deepest = 0.0f;
                for (auto r : reduction) deepest = juce::jmax (deepest, r);
                blockCut = juce::jmax (blockCut, deepest);

                for (int ch = 0; ch < numCh; ++ch)
                    for (auto& f : carveEq[(size_t) ch])
                        x[ch] = f.process (x[ch]);

                if (monoOn && numCh == 2)
                {
                    float l0, h0, l1, h1;
                    mono[0].process (x[0], l0, h0);
                    mono[1].process (x[1], l1, h1);
                    const float m = 0.5f * (l0 + l1);
                    x[0] = m + h0;
                    x[1] = m + h1;
                }

                // Phase check in the sub while the kick sounds.
                if (havePartner)
                {
                    float kl, kh, bl, bh;
                    kickSub.process (partnerNow[(size_t) i], kl, kh);
                    bassSub.process (dryMono * inv, bl, bh);   // before the sub split: the kick gets the same split
                    xy = xy * corrDecay + (double) kl * bl;
                    xx = xx * corrDecay + (double) kl * kl;
                    yy = yy * corrDecay + (double) bl * bl;
                }
            }
            else
            {
                // Punch: a short lift on the kick's attack, watched punchLookahead early.
                const int ahead = (delayWrite - lookahead + punchLookahead) & (delaySize - 1);
                float a = 0.0f;
                for (int ch = 0; ch < numCh; ++ch) a += std::abs (delay[(size_t) ch][(size_t) ahead]);
                a = a * g / (float) numCh;
                fastEnv = a > fastEnv ? a + (fastEnv - a) * fastAtt : a + (fastEnv - a) * fastRel;
                slowEnv = a > slowEnv ? a + (slowEnv - a) * slowAtt : a + (slowEnv - a) * slowRel;
                if (punch > 0.0f && slowEnv > 1.0e-5f)
                {
                    const float liftDb = juce::jlimit (0.0f, 9.0f, 20.0f * std::log10 ((fastEnv + 1.0e-9f) / slowEnv)) * punch * 0.5f;
                    const float lift = dbToGain (liftDb);
                    for (int ch = 0; ch < numCh; ++ch) x[ch] *= lift;
                }
            }

            float outMono = 0.0f;
            for (int ch = 0; ch < numCh; ++ch)
            {
                const float y = p.delta ? dry[ch] - x[ch] : x[ch];
                buffer.setSample (ch, start + i, y);
                outMono += x[ch];
            }
            if (linkOn)
                me.output.write (pos - lookahead + i, outMono / (float) numCh);

            delayWrite = (delayWrite + 1) & (delaySize - 1);
        }

        if (linkOn)
            me.lastOutputPos.store (pos - lookahead + n - 1, std::memory_order_release);
    }

    // Read-outs.
    linked = linkOn && found > 0;
    partners = linkOn ? found : 0;
    for (int b = 0; b < KeelLink::numBands; ++b)
    {
        cut[(size_t) b].store (reduction[(size_t) b], std::memory_order_relaxed);
        if (member.valid()) me.bandCutDb[(size_t) b].store (reduction[(size_t) b], std::memory_order_relaxed);
    }
    cutNow = blockCut;
    if (member.valid() && isBass)
    {
        float prev = me.cutPeakDb.load (std::memory_order_relaxed);
        while (blockCut > prev && ! me.cutPeakDb.compare_exchange_weak (prev, blockCut)) {}
    }
    if (isBass && xx > 1.0e-9 && yy > 1.0e-9)
        correlation = (float) (xy / std::sqrt (xx * yy));
}
