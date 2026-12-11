#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

// Parameter IDs are permanent: never rename, reuse or change the meaning/range of one in place
// (see shared/rba/README.md, "Saved sessions stay compatible").
namespace ParamID
{
    inline constexpr auto depth            = "depth";            // dB, how deep Matte may cut (and how hard it works)
    inline constexpr auto focus            = "focus";            // %, 0 surgical .. 100 broad
    inline constexpr auto speed            = "speed";            // %, 0 fast .. 100 smooth
    inline constexpr auto rangeLow         = "rangeLow";         // Hz, lower edge of the working range
    inline constexpr auto rangeHigh        = "rangeHigh";        // Hz, upper edge
    inline constexpr auto balance          = "balance";          // %, 0 all Moving .. 100 all Fixed (learned)
    inline constexpr auto toneProtect      = "toneProtect";      // spare the voice's fundamental and low harmonics
    inline constexpr auto transientProtect = "transientProtect"; // ease off on attacks
    inline constexpr auto brightnessKeep   = "brightnessKeep";   // give back part of the overall top end
    inline constexpr auto phase            = "phase";            // Live / Natural / Linear
    inline constexpr auto stereo           = "stereo";           // Link / Mid-Side / Split
    inline constexpr auto sidechain        = "sidechain";        // detect on the external sidechain input
    inline constexpr auto delta            = "delta";            // listen to what is removed
    inline constexpr auto mix              = "mix";              // %
    inline constexpr auto output           = "output";           // dB
    inline constexpr auto autoGain         = "autoGain";         // make up the level the softening took
    inline constexpr auto learnLength      = "learnLength";      // 10 s / 20 s / Whole Song
}

namespace Choices
{
    inline const juce::StringArray& phases()      { static const juce::StringArray p { "Live", "Natural", "Linear" }; return p; }
    inline const juce::StringArray& stereo()      { static const juce::StringArray s { "Link", "Mid-Side", "Split" }; return s; }
    inline const juce::StringArray& learnLength() { static const juce::StringArray l { "10 s", "20 s", "Whole Song" }; return l; }
    inline float learnSeconds (int index)         { static const float s[] = { 10.0f, 20.0f, 0.0f }; return s[juce::jlimit (0, 2, index)]; }
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
