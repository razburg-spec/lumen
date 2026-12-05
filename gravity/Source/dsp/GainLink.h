#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <atomic>

// Cross-instance link: Gravity instances in the same Link group (1..4) compress together, as if
// they sat on one bus. Each instance publishes its OWN gain reduction once per block (never the
// floor it received, so the group can't latch), and takes the group's largest as a floor for
// its own. Members that haven't processed for 250 ms (bypassed, stopped transport) drop out.
// Shared through a process-wide table, so it links instances of the same plug-in binary
// (all AAX instances in Pro Tools, all VST3 instances in a host). One buffer of lag between tracks.
namespace GainLink
{
    constexpr int numGroups = 4;
    constexpr int numSlots = 128;
    constexpr juce::uint32 staleMs = 250;

    struct Slot
    {
        std::atomic<bool> used { false };
        std::atomic<int> group { 0 };          // 0 = not linked
        std::atomic<float> grDb { 0.0f };       // own gain reduction, max over the last block
        std::atomic<juce::uint32> stamp { 0 };  // ms counter when published
    };

    inline std::array<Slot, numSlots>& table()
    {
        static std::array<Slot, numSlots> slots;
        return slots;
    }

    // Owns one slot for the lifetime of an engine. Claiming happens off the audio thread.
    class Member
    {
    public:
        Member()
        {
            auto& t = table();
            for (int i = 0; i < numSlots; ++i)
            {
                bool expected = false;
                if (t[(size_t) i].used.compare_exchange_strong (expected, true))
                {
                    index = i;
                    t[(size_t) i].group = 0;
                    t[(size_t) i].grDb = 0.0f;
                    break;
                }
            }
        }
        ~Member()
        {
            if (index >= 0)
            {
                auto& s = table()[(size_t) index];
                s.group = 0;
                s.used = false;
            }
        }

        bool valid() const { return index >= 0; }

        // Publish this instance's own reduction and return the largest of the others in the group
        // (0 when alone or not linked). members receives how many other instances are linked.
        float exchange (int group, float ownGrDb, int& members)
        {
            members = 0;
            if (index < 0)
                return 0.0f;
            auto& t = table();
            auto& me = t[(size_t) index];
            const auto now = juce::Time::getMillisecondCounter();
            me.group.store (group);
            me.grDb.store (ownGrDb);
            me.stamp.store (now);
            if (group <= 0)
                return 0.0f;
            float floorDb = 0.0f;
            for (int i = 0; i < numSlots; ++i)
            {
                if (i == index)
                    continue;
                auto& s = t[(size_t) i];
                if (! s.used.load (std::memory_order_relaxed) || s.group.load (std::memory_order_relaxed) != group)
                    continue;
                if (now - s.stamp.load (std::memory_order_relaxed) > staleMs)
                    continue;
                ++members;
                floorDb = juce::jmax (floorDb, s.grDb.load (std::memory_order_relaxed));
            }
            return floorDb;
        }

    private:
        int index = -1;
        JUCE_DECLARE_NON_COPYABLE (Member)
    };
}
