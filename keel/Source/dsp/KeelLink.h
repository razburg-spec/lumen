#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <atomic>

// The link between Keel instances: one on the kick, one on the bass (or several of each), in the
// same pair (A..D). Shared through a process-wide table, so it links instances of the same plug-in
// binary (all AAX instances in Pro Tools, all VST3 instances in one host process).
//
// Timing (why the ducking lands on the sample): every instance writes its raw input into its own
// ring, stamped with the host timeline position of each sample. Every instance also delays its own
// audio by the same lookahead (one host block plus a few ms) and reports that as latency, so the
// host keeps all tracks aligned. When the bass instance processes timeline [T, T+N), it outputs
// source time [T-L, T-L+N) and needs the kick up to T-L+N+lookahead <= T, which the kick instance
// has already written in the previous block, whatever order the host runs the tracks in.
// Samples are matched by their timeline stamp, so loops, locates and a partner that is not playing
// read as silence instead of the wrong audio.
namespace KeelLink
{
    enum Role { kick = 0, bass = 1 };

    constexpr int numPairs = 4;          // A..D
    constexpr int numSlots = 16;         // instances that can be linked at once in one process
    constexpr int ringSize = 1 << 14;    // > lookahead + largest block + the meter window at 192 kHz
    constexpr int ringMask = ringSize - 1;
    constexpr int numBands = 10;         // carve bands (1/3 octave, 31.5 Hz .. 250 Hz)
    constexpr juce::uint32 staleMs = 400;
    constexpr int maxShared = 16;        // shared parameter values per pair

    struct Ring
    {
        std::array<std::atomic<float>, ringSize> sample {};
        std::array<std::atomic<juce::int64>, ringSize> stamp {};

        void write (juce::int64 pos, float v)
        {
            const auto i = (size_t) (pos & ringMask);
            sample[i].store (v, std::memory_order_relaxed);
            stamp[i].store (pos, std::memory_order_release);
        }

        // The sample written for timeline position pos, or 0 when there is none (yet).
        float read (juce::int64 pos) const
        {
            const auto i = (size_t) (pos & ringMask);
            if (stamp[i].load (std::memory_order_acquire) != pos)
                return 0.0f;
            return sample[i].load (std::memory_order_relaxed);
        }

        bool has (juce::int64 pos) const { return stamp[(size_t) (pos & ringMask)].load (std::memory_order_acquire) == pos; }

        void clear()
        {
            for (auto& s : stamp) s.store (-1, std::memory_order_relaxed);
        }
    };

    struct Slot
    {
        std::atomic<bool> used { false };
        std::atomic<int> pair { 0 };                 // 1..numPairs, 0 = not linked
        std::atomic<int> role { kick };
        std::atomic<juce::uint32> stamp { 0 };       // ms counter of the last processed block
        std::atomic<double> sampleRate { 0.0 };
        std::atomic<float> gain { 1.0f };            // the level this instance applies (partner scales its view)
        std::atomic<juce::int64> lastOutputPos { -1 };
        std::atomic<float> cutPeakDb { 0.0f };       // deepest carve since the screen last read it (bass)
        std::array<std::atomic<float>, numBands> bandCutDb {};
        Ring input, output;                          // raw input (mono), processed output (mono)
    };

    // The shared settings of a pair. Every change gets a new, globally increasing version, so an
    // instance can tell whether the pair moved on since it last looked.
    struct PairState
    {
        std::atomic<juce::uint32> version { 0 };
        std::array<std::atomic<float>, maxShared> values {};
    };

    struct Table
    {
        std::array<Slot, numSlots> slots;
        std::array<PairState, numPairs> pairs;
        std::atomic<juce::uint32> versionCounter { 0 };
    };

    inline Table& table()
    {
        static Table t;
        return t;
    }

    inline bool fresh (const Slot& s, juce::uint32 now)
    {
        return s.used.load (std::memory_order_relaxed) && now - s.stamp.load (std::memory_order_relaxed) <= staleMs;
    }

    // Owns one slot for the lifetime of a plug-in instance. Claimed and released on the message thread.
    class Member
    {
    public:
        Member()
        {
            auto& t = table();
            for (int i = 0; i < numSlots; ++i)
            {
                bool expected = false;
                if (t.slots[(size_t) i].used.compare_exchange_strong (expected, true))
                {
                    index = i;
                    auto& s = t.slots[(size_t) i];
                    s.pair = 0;
                    s.stamp = 0;
                    s.lastOutputPos = -1;
                    s.input.clear();
                    s.output.clear();
                    break;
                }
            }
        }

        ~Member()
        {
            if (index >= 0)
            {
                auto& s = slot();
                s.pair = 0;
                s.used = false;
            }
        }

        bool valid() const { return index >= 0; }
        int slotIndex() const { return index; }
        Slot& slot() const { return table().slots[(size_t) index]; }

        // Audio thread, once per block: who I am right now.
        void announce (int pair, int role, double sampleRate, float gain)
        {
            if (index < 0) return;
            auto& s = slot();
            s.pair.store (pair, std::memory_order_relaxed);
            s.role.store (role, std::memory_order_relaxed);
            s.sampleRate.store (sampleRate, std::memory_order_relaxed);
            s.gain.store (gain, std::memory_order_relaxed);
            s.stamp.store (juce::Time::getMillisecondCounter(), std::memory_order_relaxed);
        }

        // Calls fn (Slot&) for every live partner (same pair, the other role, same sample rate).
        template <typename Fn>
        int forEachPartner (int pair, int role, double sampleRate, Fn&& fn) const
        {
            if (index < 0 || pair <= 0) return 0;
            const auto now = juce::Time::getMillisecondCounter();
            int n = 0;
            for (int i = 0; i < numSlots; ++i)
            {
                if (i == index) continue;
                auto& s = table().slots[(size_t) i];
                if (! fresh (s, now) || s.pair.load (std::memory_order_relaxed) != pair
                    || s.role.load (std::memory_order_relaxed) == role
                    || std::abs (s.sampleRate.load (std::memory_order_relaxed) - sampleRate) > 0.5)
                    continue;
                fn (s);
                ++n;
            }
            return n;
        }

        // Every live member of a pair with the given role, me included.
        template <typename Fn>
        int forEachInPair (int pair, int role, Fn&& fn) const
        {
            if (pair <= 0) return 0;
            const auto now = juce::Time::getMillisecondCounter();
            int n = 0;
            for (int i = 0; i < numSlots; ++i)
            {
                auto& s = table().slots[(size_t) i];
                if (! fresh (s, now) || s.pair.load (std::memory_order_relaxed) != pair || s.role.load (std::memory_order_relaxed) != role)
                    continue;
                fn (s);
                ++n;
            }
            return n;
        }

        int othersInPair (int pair) const
        {
            if (index < 0 || pair <= 0) return 0;
            const auto now = juce::Time::getMillisecondCounter();
            int n = 0;
            for (int i = 0; i < numSlots; ++i)
                if (i != index && fresh (table().slots[(size_t) i], now) && table().slots[(size_t) i].pair.load() == pair)
                    ++n;
            return n;
        }

    private:
        int index = -1;
        JUCE_DECLARE_NON_COPYABLE (Member)
    };

    inline PairState* pairState (int pair)
    {
        return pair >= 1 && pair <= numPairs ? &table().pairs[(size_t) pair - 1] : nullptr;
    }

    inline juce::uint32 nextVersion() { return table().versionCounter.fetch_add (1) + 1; }
}
