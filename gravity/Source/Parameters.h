#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

// Parameter IDs are permanent: never rename, reuse or change the meaning/range of one in place
// (see shared/rba/README.md, "Saved sessions stay compatible").
namespace ParamID
{
    inline constexpr auto mode        = "mode";        // VCA / Vari-Mu / Diode / Discrete / Digital
    inline constexpr auto topology    = "topology";    // Feed-forward / Feedback
    inline constexpr auto threshold   = "threshold";   // dB
    inline constexpr auto ratio       = "ratio";       // stepped choice
    inline constexpr auto attack      = "attack";      // stepped choice, ms
    inline constexpr auto release     = "release";     // ms (Manual)
    inline constexpr auto releaseMode = "releaseMode"; // Manual / Auto / Sync
    inline constexpr auto syncNote    = "syncNote";    // note value for Sync
    inline constexpr auto detector    = "detector";    // 0 = Peak .. 100 = AVG
    inline constexpr auto scHpf       = "scHpf";       // detector high-pass, 20 Hz = off
    inline constexpr auto extKey      = "extKey";      // detector listens to the host sidechain
    inline constexpr auto color       = "color";       // %
    inline constexpr auto oversample  = "oversample";  // 1x / 2x / 4x (Color stage)
    inline constexpr auto mix         = "mix";         // %
    inline constexpr auto makeup      = "makeup";      // dB
    inline constexpr auto autoGain    = "autoGain";    // level-matched listening
    inline constexpr auto zoneLink    = "zoneLink";    // Immersive: % how tightly the speaker zones compress together
    inline constexpr auto processLfe  = "processLfe";  // Immersive: compress the LFE too (off = untouched)
    inline constexpr auto linkGroup   = "linkGroup";   // Off / 1..4: compress together with other Gravity instances
}

namespace Choices
{
    inline const juce::StringArray& linkGroups() { static const juce::StringArray g { "Off", "1", "2", "3", "4" }; return g; }
    inline const juce::StringArray& ratios()
    {
        static const juce::StringArray r { "1:1", "1.5:1", "2:1", "3:1", "4:1", "6:1", "10:1", "20:1" };
        return r;
    }
    inline float ratioValue (int index)
    {
        static const float v[] = { 1.0f, 1.5f, 2.0f, 3.0f, 4.0f, 6.0f, 10.0f, 20.0f };
        return v[juce::jlimit (0, 7, index)];
    }

    inline const juce::StringArray& attacks()
    {
        static const juce::StringArray a { "0.1", "0.3", "1", "3", "10", "30" };
        return a;
    }
    inline float attackMs (int index)
    {
        static const float v[] = { 0.1f, 0.3f, 1.0f, 3.0f, 10.0f, 30.0f };
        return v[juce::jlimit (0, 5, index)];
    }

    inline const juce::StringArray& releaseModes()
    {
        static const juce::StringArray m { "Manual", "Auto", "Sync" };
        return m;
    }

    inline const juce::StringArray& syncNotes()
    {
        static const juce::StringArray s { "1/64", "1/32", "1/16T", "1/16", "1/8T", "1/16D", "1/8", "1/4T", "1/8D", "1/4", "1/4D", "1/2", "1 bar" };
        return s;
    }
    // Length of each note value in quarter notes.
    inline float syncBeats (int index)
    {
        static const float v[] = { 1.0f / 16, 1.0f / 8, 1.0f / 6, 1.0f / 4, 1.0f / 3, 3.0f / 8, 1.0f / 2, 2.0f / 3, 3.0f / 4, 1.0f, 1.5f, 2.0f, 4.0f };
        return v[juce::jlimit (0, 12, index)];
    }

    inline const juce::StringArray& topologies()
    {
        static const juce::StringArray t { "Feed-forward", "Feedback" };
        return t;
    }

    inline const juce::StringArray& oversampling()
    {
        static const juce::StringArray o { "1x", "2x", "4x" };
        return o;
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
