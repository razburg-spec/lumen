#include "VelumEngine.h"

using namespace velum;

namespace
{
    constexpr int followInterval = 32;

    float smoothstep (float lo, float hi, float x)
    {
        const float t = juce::jlimit (0.0f, 1.0f, (x - lo) / (hi - lo));
        return t * t * (3.0f - 2.0f * t);
    }

    float lerp (float a, float b, float t) { return a + (b - a) * t; }
}

//==============================================================================
// Learn: STFT analysis of the incoming voice on a background thread.
class VelumEngine::Learner : private juce::Thread
{
public:
    explicit Learner (VelumEngine& e) : juce::Thread ("Velum Learn"), engine (e)
    {
        startThread (juce::Thread::Priority::low);
    }
    ~Learner() override { stopThread (2000); }

    void prepare (double sampleRate)
    {
        const juce::ScopedLock sl (lock);
        sr = sampleRate;
        fifo.reset();
        buildGrid();
        restart();
    }

    // Lock-free (may be called from the audio thread): the analysis thread starts over on its next pass.
    void restart() { restartRequested.store (true); }

    // Audio thread: feed mono samples while listening.
    void push (const float* x, int n)
    {
        const auto scope = fifo.write (n);
        if (scope.blockSize1 > 0) std::copy (x, x + scope.blockSize1, fifoBuffer.data() + scope.startIndex1);
        if (scope.blockSize2 > 0) std::copy (x + scope.blockSize1, x + scope.blockSize1 + scope.blockSize2, fifoBuffer.data() + scope.startIndex2);
    }

    // Exposed for the render test: analyse a whole recording at once (blocking).
    VelumEngine::LearnMap analyseNow (const float* x, int n, bool& ok)
    {
        const juce::ScopedLock sl (lock);
        frameFill = 0; activeFrames = 0; sibFrames.clear();
        for (int i = 0; i < n; ++i) feed (x[i]);
        return finish (ok);
    }

private:
    static constexpr int fftOrder = 11, fftSize = 1 << fftOrder, hop = fftSize / 4;
    static constexpr int gridSize = 96;
    static constexpr float gridLo = 1500.0f, gridHi = 16000.0f;

    void buildGrid()
    {
        const double hiHz = juce::jmin ((double) gridHi, sr * 0.45);
        const double octs = std::log2 (hiHz / gridLo);
        spacing = (float) (octs / gridSize);
        for (int g = 0; g < gridSize; ++g)
        {
            gridFreq[(size_t) g] = (float) (gridLo * std::pow (2.0, (g + 0.5) * octs / gridSize));
            const double f0 = gridLo * std::pow (2.0, g * octs / gridSize), f1 = gridLo * std::pow (2.0, (g + 1) * octs / gridSize);
            gridBin0[(size_t) g] = (int) std::ceil (f0 * fftSize / sr);
            gridBin1[(size_t) g] = juce::jmax (gridBin0[(size_t) g] + 1, (int) std::ceil (f1 * fftSize / sr));
        }
        for (int i = 0; i < fftSize; ++i)
            window[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / (float) fftSize);
    }

    void run() override
    {
        std::vector<float> chunk (4096);
        while (! threadShouldExit())
        {
            wait (20);
            if (engine.learnState.load() != VelumEngine::learnListening)
                continue;

            const juce::ScopedLock sl (lock);
            if (restartRequested.exchange (false))
            {
                frameFill = 0; activeFrames = 0; sibFrames.clear();
                const int stale = fifo.getNumReady();   // audio from before the restart
                { const auto discard = fifo.read (stale); juce::ignoreUnused (discard); }
            }
            for (;;)
            {
                const int n = juce::jmin ((int) chunk.size(), fifo.getNumReady());
                if (n <= 0) break;
                const auto scope = fifo.read (n);
                std::copy (fifoBuffer.data() + scope.startIndex1, fifoBuffer.data() + scope.startIndex1 + scope.blockSize1, chunk.data());
                std::copy (fifoBuffer.data() + scope.startIndex2, fifoBuffer.data() + scope.startIndex2 + scope.blockSize2, chunk.data() + scope.blockSize1);
                for (int i = 0; i < n; ++i) feed (chunk[(size_t) i]);
            }

            const float activeSec = (float) activeFrames * hop / (float) sr;
            engine.learnProgress = juce::jlimit (0.0f, 1.0f, activeSec / targetSeconds);
            const bool enough = activeSec >= targetSeconds && (int) sibFrames.size() >= 30;
            const bool timeout = activeSec >= targetSeconds * 2.0f;
            if (enough || timeout)
            {
                bool ok = false;
                const auto m = finish (ok);
                if (ok)
                {
                    engine.setMap (m);
                    engine.learnState = VelumEngine::learnDone;
                }
                else
                {
                    engine.learnState = VelumEngine::learnFailed;
                }
            }
        }
    }

    void feed (float x)
    {
        frame[(size_t) frameFill++] = x;
        if (frameFill < fftSize)
            return;
        analyseFrame();
        std::copy (frame.begin() + hop, frame.end(), frame.begin());
        frameFill = fftSize - hop;
    }

    void analyseFrame()
    {
        double rms = 0.0;
        for (int i = 0; i < fftSize; ++i) rms += (double) frame[(size_t) i] * frame[(size_t) i];
        rms = std::sqrt (rms / fftSize);
        if (20.0 * std::log10 (rms + 1.0e-12) < -50.0)
            return;   // silence or breath between phrases
        ++activeFrames;

        std::fill (fftData.begin(), fftData.end(), 0.0f);
        for (int i = 0; i < fftSize; ++i) fftData[(size_t) i] = frame[(size_t) i] * window[(size_t) i];
        fft.performFrequencyOnlyForwardTransform (fftData.data());

        auto binOf = [this] (double hz) { return juce::jlimit (1, fftSize / 2 - 1, (int) std::round (hz * fftSize / sr)); };
        double total = 0.0, hf = 0.0, low = 0.0, logSum = 0.0, linSum = 0.0;
        const int b80 = binOf (80.0), b1k = binOf (1000.0), b3k = binOf (3000.0), bTop = binOf (juce::jmin (16000.0, sr * 0.45));
        for (int k = b80; k <= bTop; ++k)
        {
            const double p = (double) fftData[(size_t) k] * fftData[(size_t) k];
            total += p;
            if (k >= b3k) { hf += p; logSum += std::log (p + 1.0e-20); linSum += p; }
            if (k < b1k) low += p;
        }
        if (total <= 0.0)
            return;
        const int nHf = bTop - b3k + 1;
        const double flatness = std::exp (logSum / nHf) / (linSum / nHf + 1.0e-20);
        const double hfRatio = hf / total, lowRatio = low / total;

        // Sibilant: most of the energy above 3 kHz, little voicing below 1 kHz, noise-like (flat) top end.
        if (hfRatio > 0.45 && lowRatio < 0.25 && flatness > 0.08 && sibFrames.size() < 4000)
        {
            std::array<float, gridSize> shape {};
            for (int g = 0; g < gridSize; ++g)
            {
                double e = 0.0;
                for (int k = gridBin0[(size_t) g]; k < gridBin1[(size_t) g] && k < fftSize / 2; ++k)
                    e += (double) fftData[(size_t) k] * fftData[(size_t) k];
                shape[(size_t) g] = (float) (e / total);
            }
            sibFrames.push_back (shape);
        }
    }

    VelumEngine::LearnMap finish (bool& ok)
    {
        VelumEngine::LearnMap m;
        ok = false;
        const int n = (int) sibFrames.size();
        if (n < 8)
            return m;

        // Average sibilant spectrum (dB per octave, so wider grid cells do not weigh more).
        std::array<float, gridSize> mean {}, smooth {}, detail {}, score {};
        for (int g = 0; g < gridSize; ++g)
        {
            double acc = 0.0;
            for (auto& s : sibFrames) acc += s[(size_t) g];
            mean[(size_t) g] = powerToDb ((float) (acc / n) / spacing);
        }
        const int half = juce::jmax (1, (int) std::round (0.5f / spacing));   // +-1/2 octave
        float top = -200.0f;
        for (int g = 0; g < gridSize; ++g)
        {
            double acc = 0.0; int c = 0;
            for (int j = juce::jmax (0, g - half); j <= juce::jmin (gridSize - 1, g + half); ++j) { acc += mean[(size_t) j]; ++c; }
            smooth[(size_t) g] = (float) (acc / c);
            detail[(size_t) g] = mean[(size_t) g] - smooth[(size_t) g];
            top = juce::jmax (top, mean[(size_t) g]);
        }
        for (int g = 0; g < gridSize; ++g)
            score[(size_t) g] = detail[(size_t) g] + 0.35f * (mean[(size_t) g] - top);

        // Candidates: local maxima of the score between 2.5 and 14 kHz, within 15 dB of the strongest region.
        std::vector<int> cand;
        for (int g = 1; g < gridSize - 1; ++g)
            if (gridFreq[(size_t) g] >= 2500.0f && gridFreq[(size_t) g] <= 14000.0f && mean[(size_t) g] >= top - 15.0f
                && score[(size_t) g] >= score[(size_t) g - 1] && score[(size_t) g] > score[(size_t) g + 1])
                cand.push_back (g);
        if (cand.empty())
        {
            int best = 0;
            for (int g = 0; g < gridSize; ++g)
                if (gridFreq[(size_t) g] >= 2500.0f && gridFreq[(size_t) g] <= 14000.0f && mean[(size_t) g] > mean[(size_t) best]) best = g;
            cand.push_back (best);
        }
        std::sort (cand.begin(), cand.end(), [&] (int a, int b) { return score[(size_t) a] > score[(size_t) b]; });

        std::vector<int> picked;
        for (int g : cand)
        {
            if ((int) picked.size() >= VelumEngine::maxBands) break;
            if (! picked.empty() && detail[(size_t) g] < 0.8f) continue;
            bool clear = true;
            for (int p : picked)
                if (std::abs (std::log2 (gridFreq[(size_t) g] / gridFreq[(size_t) p])) < 1.0f / 3.0f) clear = false;
            if (clear) picked.push_back (g);
        }
        std::sort (picked.begin(), picked.end());

        for (int g : picked)
        {
            // Width: where the region falls 3 dB below its peak (or its detail runs out).
            int l = g, r = g;
            while (l > 0 && mean[(size_t) l - 1] > mean[(size_t) g] - 3.0f && detail[(size_t) l - 1] > detail[(size_t) g] - 3.0f) --l;
            while (r < gridSize - 1 && mean[(size_t) r + 1] > mean[(size_t) g] - 3.0f && detail[(size_t) r + 1] > detail[(size_t) g] - 3.0f) ++r;
            VelumEngine::Band b;
            b.freq = gridFreq[(size_t) g];
            b.octaves = juce::jlimit (0.3f, 1.4f, (float) (r - l + 1) * spacing);
            b.rangeDb = juce::jlimit (0.35f, 1.0f, 1.0f - (top - mean[(size_t) g]) / 15.0f);

            // The band's usual share of the voice during sibilants (median over the sibilant frames).
            std::vector<float> rel;
            rel.reserve (sibFrames.size());
            const float lo = b.freq * std::pow (2.0f, -b.octaves * 0.5f), hi = b.freq * std::pow (2.0f, b.octaves * 0.5f);
            for (auto& s : sibFrames)
            {
                double e = 0.0;
                for (int j = 0; j < gridSize; ++j)
                    if (gridFreq[(size_t) j] >= lo && gridFreq[(size_t) j] <= hi) e += s[(size_t) j];
                rel.push_back (powerToDb ((float) e));
            }
            std::nth_element (rel.begin(), rel.begin() + (long) rel.size() / 2, rel.end());
            b.typicalRel = juce::jlimit (-24.0f, -1.0f, rel[rel.size() / 2] + 1.0f);   // + the detector's filter skirts
            m.bands[(size_t) m.numBands++] = b;
        }
        ok = m.numBands > 0;
        return m;
    }

    VelumEngine& engine;
    juce::CriticalSection lock;
    double sr = 48000.0;
    float spacing = 0.035f;
    static constexpr float targetSeconds = 12.0f;
    juce::AbstractFifo fifo { 1 << 18 };
    std::vector<float> fifoBuffer = std::vector<float> (1 << 18);
    juce::dsp::FFT fft { fftOrder };
    std::array<float, fftSize> frame {}, window {};
    std::array<float, fftSize * 2> fftData {};
    std::array<float, gridSize> gridFreq {};
    std::array<int, gridSize> gridBin0 {}, gridBin1 {};
    int frameFill = 0, activeFrames = 0;
    std::vector<std::array<float, gridSize>> sibFrames;
    std::atomic<bool> restartRequested { false };

    friend class VelumEngine;
};

//==============================================================================
VelumEngine::VelumEngine() : learner (std::make_unique<Learner> (*this))
{
    activeMap = defaultMap();
}

VelumEngine::~VelumEngine() = default;

VelumEngine::LearnMap VelumEngine::defaultMap()
{
    LearnMap m;
    m.numBands = 3;
    m.bands[0] = { 4300.0f, 0.9f, 0.7f, -9.0f };
    m.bands[1] = { 7200.0f, 0.8f, 1.0f, -7.0f };
    m.bands[2] = { 10500.0f, 0.9f, 0.6f, -10.0f };
    return m;
}

juce::String VelumEngine::bandName (float f)
{
    return f < 5000.0f ? "Sh" : (f < 9500.0f ? "S" : "Air");
}

VelumEngine::LearnMap VelumEngine::analyse (const float* mono, int numSamples, bool& ok)
{
    return learner->analyseNow (mono, numSamples, ok);
}

VelumEngine::LearnMap VelumEngine::map() const
{
    const juce::SpinLock::ScopedLockType sl (mapLock);
    return sharedMap;
}

void VelumEngine::setMap (const LearnMap& m)
{
    {
        const juce::SpinLock::ScopedLockType sl (mapLock);
        sharedMap = m;
    }
    mapValid = m.valid();
    ++mapVersion;
}

void VelumEngine::startLearn()
{
    learner->restart();
    learnProgress = 0.0f;
    learnState = learnListening;
}

void VelumEngine::cancelLearn()
{
    learnState = map().valid() ? learnDone : learnIdle;
}

void VelumEngine::prepare (double sampleRate, int maxBlock, int numChannels)
{
    sr = sampleRate;
    blockMax = juce::jmax (1, maxBlock);
    channels = juce::jlimit (1, 2, numChannels);
    firTaps = (int) std::round (255.0 * sr / 48000.0) | 1;
    firTaps = juce::jlimit (63, 1023, firTaps);
    firDelay = (firTaps - 1) / 2;
    maxLookahead = (int) std::ceil (0.010 * sr);
    for (auto& p : proc)
    {
        p.delay.prepare (maxLookahead + firDelay + 2);
        for (auto& f : p.fir) f.prepare (firTaps);
    }
    dry.setSize (2, blockMax);
    detIn.setSize (2, blockMax);
    eventLen = juce::jmax (1, (int) std::round (0.020 * sr));
    learner->prepare (sr);
    designedFreq.fill (0.0f);
    reset();
}

void VelumEngine::reset()
{
    for (auto& d : det)
    {
        d.hf.setHighPass (sr, 3000.0);
        d.hf.reset();
        d.fullEnv.value = d.hfEnv.value = 0.0f;
        for (int b = 0; b < maxBands; ++b)
        {
            d.bp[(size_t) b].reset(); d.lo[(size_t) b].reset(); d.hi[(size_t) b].reset();
            d.bandEnv[(size_t) b].value = d.loEnv[(size_t) b].value = d.hiEnv[(size_t) b].value = 0.0f;
        }
        d.gr.fill (0.0f);
        d.shift.fill (0.0f);
    }
    for (auto& p : proc)
    {
        p.delay.reset();
        for (auto& b : p.bp) b.reset();
        for (auto& f : p.fir) f.reset();
    }
    eventSamples = 0;
    eventMax = 0.0f;
}

int VelumEngine::latencyFor (const Params& p) const
{
    if (p.phase == Phase::zeroLatency)
        return 0;
    const int la = juce::jlimit (0, maxLookahead, (int) std::round (p.lookaheadMs * 0.001 * sr));
    return p.phase == Phase::linear ? la + firDelay : la;
}

void VelumEngine::configure (const Params& p)
{
    {
        const juce::SpinLock::ScopedTryLockType sl (mapLock);
        if (sl.isLocked() && seenMapVersion != mapVersion.load())
        {
            seenMapVersion = mapVersion.load();
            activeMap = sharedMap.valid() ? sharedMap : defaultMap();
        }
    }

    std::array<Band, maxBands> next {};
    int n = 0;
    if (p.mode == Mode::single)
    {
        next[0] = p.single; n = 1;
    }
    else if (p.mode == Mode::dual)
    {
        next[0] = p.sh; next[1] = p.s; n = 2;
    }
    else
    {
        n = activeMap.numBands;
        const float widthScale = lerp (1.35f, 0.7f, p.character);   // Soft: wider and gentler; Precise: narrow
        for (int b = 0; b < n; ++b)
        {
            next[(size_t) b] = activeMap.bands[(size_t) b];
            next[(size_t) b].freq = juce::jlimit (1500.0f, 18000.0f, activeMap.bands[(size_t) b].freq * std::pow (2.0f, p.senseShift[(size_t) b] / 12.0f));
            next[(size_t) b].rangeDb = activeMap.bands[(size_t) b].rangeDb * p.senseRangeDb;
            next[(size_t) b].octaves = juce::jlimit (0.2f, 2.0f, activeMap.bands[(size_t) b].octaves * widthScale);
        }
    }

    if (n != numBands)
        for (auto& d : det) { for (int b = n; b < maxBands; ++b) { d.gr[(size_t) b] = 0.0f; d.shift[(size_t) b] = 0.0f; } }
    numBands = n;

    const bool phaseChanged = p.phase != currentPhase || p.midSide != currentMidSide;
    currentPhase = p.phase;
    currentMidSide = p.midSide;
    if (phaseChanged)
        for (auto& pc : proc) { for (auto& b : pc.bp) b.reset(); for (auto& f : pc.fir) f.reset(); }

    const float probe = p.follow / 3.0f;   // octaves either side
    for (int b = 0; b < numBands; ++b)
    {
        const bool baseChanged = std::abs (next[(size_t) b].freq - bands[(size_t) b].freq) > 0.5f
                                 || std::abs (next[(size_t) b].octaves - bands[(size_t) b].octaves) > 0.001f;
        bands[(size_t) b] = next[(size_t) b];
        if (baseChanged || phaseChanged)
            updateBandFilters (b, true);
        for (auto& d : det)
        {
            d.lo[(size_t) b].setBandPass (sr, bands[(size_t) b].freq * std::pow (2.0f, -juce::jmax (0.05f, probe)), bands[(size_t) b].octaves);
            d.hi[(size_t) b].setBandPass (sr, bands[(size_t) b].freq * std::pow (2.0f, juce::jmax (0.05f, probe)), bands[(size_t) b].octaves);
        }
    }
}

void VelumEngine::updateBandFilters (int b, bool force)
{
    for (int c = 0; c < 2; ++c)
    {
        auto& d = det[(size_t) c];
        const float shift = currentPhase == Phase::linear ? 0.0f : d.shift[(size_t) b];
        const float f = bands[(size_t) b].freq * std::pow (2.0f, shift);
        d.bp[(size_t) b].setBandPass (sr, f, bands[(size_t) b].octaves);
        // Processing filters follow the detector that drives them (channel 0 in Linked mode).
        if (c == 0 || currentMidSide)
        {
            for (int pc = (currentMidSide ? c : 0); pc < (currentMidSide ? c + 1 : 2); ++pc)
            {
                proc[(size_t) pc].bp[(size_t) b].setBandPass (sr, f, bands[(size_t) b].octaves);
                if (currentPhase == Phase::linear)
                    proc[(size_t) pc].fir[(size_t) b].design (sr, bands[(size_t) b].freq, bands[(size_t) b].octaves);
            }
        }
    }
    juce::ignoreUnused (force);
}

void VelumEngine::pushAnalysis (const float* monoPre, const float* monoPost, int n)
{
    int w = meters.scopeWrite.load (std::memory_order_relaxed);
    for (int i = 0; i < n; ++i)
    {
        meters.pre[(size_t) w] = monoPre[i];
        meters.post[(size_t) w] = monoPost[i];
        w = (w + 1) & (Meters::scopeSize - 1);
    }
    meters.scopeWrite.store (w, std::memory_order_release);
}

void VelumEngine::process (juce::AudioBuffer<float>& buffer, const Params& p)
{
    const int n = buffer.getNumSamples();
    const int numCh = juce::jmin (channels, buffer.getNumChannels());
    if (n <= 0 || numCh <= 0)
        return;
    if (n > blockMax)
    {
        // Hosts should not do this, but stay safe: process in slices.
        for (int start = 0; start < n; start += blockMax)
        {
            const int len = juce::jmin (blockMax, n - start);
            juce::AudioBuffer<float> slice (buffer.getArrayOfWritePointers(), numCh, start, len);
            process (slice, p);
        }
        return;
    }

    configure (p);

    const bool ms = p.midSide && numCh == 2;
    const int nDet = ms ? 2 : 1;
    const int nProc = ms ? 2 : numCh;
    const int la = latencyFor (p) - (p.phase == Phase::linear ? firDelay : 0);
    const bool linear = p.phase == Phase::linear;
    const bool wideSingle = p.mode == Mode::single && p.wide;
    bool anySolo = false;
    for (int b = 0; b < numBands; ++b) anySolo = anySolo || p.solo[(size_t) b];

    // Detector / processing inputs (M/S encoded when asked).
    float* L = buffer.getWritePointer (0);
    float* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
    float peak = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const float l = L[i], r = R != nullptr ? R[i] : l;
        peak = juce::jmax (peak, std::abs (l), std::abs (r));
        if (ms) { L[i] = 0.5f * (l + r); R[i] = 0.5f * (l - r); }
        detIn.setSample (0, i, ms ? L[i] : 0.5f * (l + r));
        if (ms) detIn.setSample (1, i, R[i]);
    }
    meters.inputPeak = juce::jmax (meters.inputPeak.load(), peak);

    // Envelope timings: Speed goes from fast (tight, for crisp S's) to smooth (natural on long Sh's).
    const float attackMs = lerp (0.3f, 4.0f, p.speed), releaseMs = lerp (15.0f, 120.0f, p.speed);
    const float aAtt = 1.0f - std::exp (-1.0f / (0.001f * attackMs * (float) sr));
    const float aRel = 1.0f - std::exp (-1.0f / (0.001f * releaseMs * (float) sr));
    const float kneeW = lerp (12.0f, 3.0f, p.character), slope = lerp (0.75f, 1.6f, p.character);
    const bool active = p.amount > 0.004f;
    const float thrOffset = 8.0f - 24.0f * p.amount;   // 50 %: sibilants above the singer's usual level start to be cut
    for (auto& d : det)
    {
        d.fullEnv.set (sr, 1.0, 30.0); d.hfEnv.set (sr, 1.0, 30.0);
        for (int b = 0; b < numBands; ++b)
        {
            d.bandEnv[(size_t) b].set (sr, 0.5, 25.0);
            d.loEnv[(size_t) b].set (sr, 2.0, 40.0); d.hiEnv[(size_t) b].set (sr, 2.0, 40.0);
        }
    }

    const float targetMix = p.mix, targetOut = dbToGain (p.outputDb);
    const float mixStep = (targetMix - smoothMix) / (float) n, outStep = (targetOut - smoothOut) / (float) n;
    std::array<std::array<float, maxBands>, 2> gains {};
    std::array<float, maxBands> bandGrMax {};
    float blockGr = 0.0f;
    const bool follow = p.follow > 0.01f && ! linear;

    for (int i = 0; i < n; ++i)
    {
        float maxGr = 0.0f;
        for (int c = 0; c < nDet; ++c)
        {
            auto& d = det[(size_t) c];
            const float x = detIn.getSample (c, i);
            const float fullDb = powerToDb (d.fullEnv.process (x * x));
            const float h = d.hf.process (x);
            const float hfDb = powerToDb (d.hfEnv.process (h * h));
            const float gate = fullDb > -65.0f ? smoothstep (-12.0f, -5.0f, hfDb - fullDb) : 0.0f;

            for (int b = 0; b < numBands; ++b)
            {
                const auto& band = bands[(size_t) b];
                const float y = d.bp[(size_t) b].process (x);
                const float rel = powerToDb (d.bandEnv[(size_t) b].process (y * y)) - fullDb;
                float target = 0.0f;
                if (active)
                {
                    const float over = rel - (band.typicalRel + thrOffset);
                    float o = 0.0f;
                    if (over >= kneeW * 0.5f) o = over;
                    else if (over > -kneeW * 0.5f) o = (over + kneeW * 0.5f) * (over + kneeW * 0.5f) / (2.0f * kneeW);
                    target = juce::jmin (band.rangeDb, o * slope) * gate;
                }
                if (p.bypass[(size_t) b])
                    target = 0.0f;   // glides out like a release, no click
                auto& gr = d.gr[(size_t) b];
                gr += (target - gr) * (target > gr ? aAtt : aRel);
                gains[(size_t) c][(size_t) b] = dbToGain (-gr);
                maxGr = juce::jmax (maxGr, gr);
                bandGrMax[(size_t) b] = juce::jmax (bandGrMax[(size_t) b], gr);

                if (follow)
                {
                    const float lo = d.lo[(size_t) b].process (x), hi = d.hi[(size_t) b].process (x);
                    d.loEnv[(size_t) b].process (lo * lo);
                    d.hiEnv[(size_t) b].process (hi * hi);
                }
            }

            if (follow && (followCounter % followInterval) == 0)
            {
                const float probe = juce::jmax (0.05f, p.follow / 3.0f);
                for (int b = 0; b < numBands; ++b)
                {
                    const float lo = powerToDb (d.loEnv[(size_t) b].value), hi = powerToDb (d.hiEnv[(size_t) b].value);
                    const float mid = powerToDb (d.bandEnv[(size_t) b].value);
                    float targetShift = 0.0f, k = 0.01f;
                    if (gate > 0.4f)
                    {
                        const float denom = lo - 2.0f * mid + hi;
                        targetShift = denom < -0.05f ? juce::jlimit (-1.0f, 1.0f, 0.5f * (lo - hi) / denom) * probe
                                                     : (hi > lo ? probe : -probe);
                        k = 0.12f;
                    }
                    auto& sh = d.shift[(size_t) b];
                    sh += (targetShift - sh) * k;
                }
            }
        }
        if (follow && (followCounter % followInterval) == 0)
            for (int b = 0; b < numBands; ++b)
            {
                const float s0 = det[0].shift[(size_t) b], s1 = det[1].shift[(size_t) b];
                if (std::abs (s0 - designedFreq[(size_t) b]) > 0.003f || (ms && std::abs (s1 - designedOct[(size_t) b]) > 0.003f))
                {
                    designedFreq[(size_t) b] = s0; designedOct[(size_t) b] = s1;
                    updateBandFilters (b, false);
                }
            }
        ++followCounter;
        if (! ms)
            for (int b = 0; b < numBands; ++b) gains[1][(size_t) b] = gains[0][(size_t) b];
        blockGr = juce::jmax (blockGr, maxGr);

        smoothMix += mixStep; smoothOut += outStep;
        float monoPost = 0.0f;
        for (int c = 0; c < nProc; ++c)
        {
            auto& pc = proc[(size_t) c];
            auto& g = gains[(size_t) (ms ? c : 0)];
            float* io = c == 0 ? L : R;
            pc.delay.push (io[i]);
            const float xd = pc.delay.tap (la);
            const float ref = linear ? pc.delay.tap (la + firDelay) : xd;
            float y, soloOut = 0.0f;
            if (wideSingle)
            {
                y = ref * g[0];
                const float u = linear ? pc.fir[0].process (xd) : (anySolo ? pc.bp[0].process (xd) : 0.0f);
                if (anySolo && p.solo[0])
                    soloOut = p.listen ? ref - y : u * g[0];
            }
            else if (linear)
            {
                float sub = 0.0f;
                for (int b = 0; b < numBands; ++b)
                {
                    const float u = pc.fir[(size_t) b].process (xd), cut = (1.0f - g[(size_t) b]) * u;
                    sub += cut;
                    if (p.solo[(size_t) b]) soloOut += p.listen ? cut : u - cut;
                }
                y = ref - sub;
            }
            else
            {
                y = xd;
                for (int b = 0; b < numBands; ++b)
                {
                    const float u = pc.bp[(size_t) b].process (y), cut = (1.0f - g[(size_t) b]) * u;
                    y -= cut;
                    if (p.solo[(size_t) b]) soloOut += p.listen ? cut : u - cut;
                }
            }
            // Solo: only the soloed bands (what is left in them, or with Delta what they remove).
            // Delta alone: everything Velum removes. Otherwise the normal output with Mix.
            const float out = anySolo ? soloOut : (p.listen ? (ref - y) : (smoothMix * y + (1.0f - smoothMix) * ref));
            io[i] = out * smoothOut;
            monoPost += io[i];
        }
        dry.setSample (0, i, ms ? L[i] : monoPost / (float) nProc);   // post, mono (the mid channel in M/S)

        eventMax = juce::jmax (eventMax, maxGr);
        if (++eventSamples >= eventLen)
        {
            const int w = meters.eventWrite.load (std::memory_order_relaxed);
            meters.events[(size_t) w].store (eventMax, std::memory_order_relaxed);
            meters.eventWrite.store ((w + 1) % Meters::eventCount, std::memory_order_release);
            eventSamples = 0;
            eventMax = 0.0f;
        }
    }
    smoothMix = targetMix; smoothOut = targetOut;

    if (ms)
        for (int i = 0; i < n; ++i)
        {
            const float m = L[i], s = R[i];
            L[i] = m + s; R[i] = m - s;
        }

    if (learnState.load (std::memory_order_relaxed) == learnListening)
        learner->push (detIn.getReadPointer (0), n);
    pushAnalysis (detIn.getReadPointer (0), dry.getReadPointer (0), n);

    meters.grDb = blockGr;
    meters.numBands = numBands;
    for (int b = 0; b < maxBands; ++b)
    {
        meters.bandGrDb[(size_t) b] = b < numBands ? bandGrMax[(size_t) b] : 0.0f;
        meters.bandFreq[(size_t) b] = b < numBands ? bands[(size_t) b].freq * std::pow (2.0f, linear ? 0.0f : det[0].shift[(size_t) b]) : 0.0f;
        meters.bandOct[(size_t) b] = b < numBands ? bands[(size_t) b].octaves : 0.0f;
    }
}
