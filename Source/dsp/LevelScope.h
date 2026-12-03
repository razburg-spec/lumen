#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <atomic>
#include <cmath>

// Live levels for the display: the source (Lumen's input) and the wet bus (what the engines
// make, before the Mix control), as smoothed energy envelopes in dBFS, one frame every ~4 ms.
// The audio thread pushes, the editor pulls; nothing locks or allocates on the audio thread,
// and nothing is pushed while no editor is open.
class LevelScope
{
public:
    static constexpr double framesPerSecond = 240.0;
    static constexpr float floorDb = -90.0f;

    struct Frame { float dryDb = floorDb, wetDb = floorDb; };
    struct Sample { float dry = 0.0f, wet = 0.0f; };   // mono sums, for the live spectrum

    void prepare (double sampleRate)
    {
        rate.store (sampleRate);
        hop = juce::jmax (1, (int) std::lround (sampleRate / framesPerSecond));
        counter = 0;
        dryEnv = wetEnv = 0.0f;
        // Energy follower: fast rise (3 ms) keeps hits sharp, a 45 ms fall keeps tails smooth
        // while still falling far faster than any reverb decays.
        attack = 1.0f - std::exp (-1.0f / (float) (0.003 * sampleRate));
        release = 1.0f - std::exp (-1.0f / (float) (0.045 * sampleRate));
    }

    // Audio thread: dry and wet are the same length; wet may be null (every engine off).
    void push (const float* const* dry, const float* const* wet, int numChannels, int numSamples)
    {
        if (! listening.load (std::memory_order_relaxed))
            return;

        {
            const auto scope = sampleFifo.write (juce::jmin (numSamples, sampleFifo.getFreeSpace()));
            const auto norm = 1.0f / (float) juce::jmax (1, numChannels);
            auto put = [&] (int dest, int src)
            {
                Sample x;
                for (int ch = 0; ch < numChannels; ++ch)
                {
                    x.dry += dry[ch][src];
                    if (wet != nullptr) x.wet += wet[ch][src];
                }
                x.dry *= norm; x.wet *= norm;
                samples[(size_t) dest] = x;
            };
            for (int i = 0; i < scope.blockSize1; ++i) put (scope.startIndex1 + i, i);
            for (int i = 0; i < scope.blockSize2; ++i) put (scope.startIndex2 + i, scope.blockSize1 + i);
        }

        for (int i = 0; i < numSamples; ++i)
        {
            float d = 0.0f, w = 0.0f;
            for (int ch = 0; ch < numChannels; ++ch)
            {
                d = juce::jmax (d, dry[ch][i] * dry[ch][i]);
                if (wet != nullptr)
                    w = juce::jmax (w, wet[ch][i] * wet[ch][i]);
            }
            dryEnv += (d > dryEnv ? attack : release) * (d - dryEnv);
            wetEnv += (w > wetEnv ? attack : release) * (w - wetEnv);
            if (++counter >= hop)
            {
                const Frame f { toDb (dryEnv), toDb (wetEnv) };
                const auto scope = fifo.write (1);
                if (scope.blockSize1 > 0)      frames[(size_t) scope.startIndex1] = f;
                else if (scope.blockSize2 > 0) frames[(size_t) scope.startIndex2] = f;
                counter = 0;
            }
        }
    }

    // Message thread.
    void setListening (bool shouldListen) { listening.store (shouldListen); }

    template <typename Fn>
    int pull (Fn&& onFrame)
    {
        const auto scope = fifo.read (fifo.getNumReady());
        for (int i = 0; i < scope.blockSize1; ++i) onFrame (frames[(size_t) (scope.startIndex1 + i)]);
        for (int i = 0; i < scope.blockSize2; ++i) onFrame (frames[(size_t) (scope.startIndex2 + i)]);
        return scope.blockSize1 + scope.blockSize2;
    }

    template <typename Fn>
    int pullSamples (Fn&& onSample)
    {
        const auto scope = sampleFifo.read (sampleFifo.getNumReady());
        for (int i = 0; i < scope.blockSize1; ++i) onSample (samples[(size_t) (scope.startIndex1 + i)]);
        for (int i = 0; i < scope.blockSize2; ++i) onSample (samples[(size_t) (scope.startIndex2 + i)]);
        return scope.blockSize1 + scope.blockSize2;
    }

    double sampleRate() const { return rate.load(); }

private:
    // Mean square to dB, scaled so a full-scale sine reads 0 dB like a peak meter.
    static float toDb (float meanSquare) { return meanSquare > 1.0e-9f ? 10.0f * std::log10 (2.0f * meanSquare) : floorDb; }

    static constexpr int capacity = 4096;   // ~17 s of frames
    juce::AbstractFifo fifo { capacity };
    std::array<Frame, (size_t) capacity> frames {};
    static constexpr int sampleCapacity = 32768;   // ~0.7 s at 48 kHz
    juce::AbstractFifo sampleFifo { sampleCapacity };
    std::array<Sample, (size_t) sampleCapacity> samples {};
    std::atomic<double> rate { 48000.0 };
    std::atomic<bool> listening { false };
    int hop = 200, counter = 0;
    float dryEnv = 0.0f, wetEnv = 0.0f, attack = 0.5f, release = 0.01f;
};
