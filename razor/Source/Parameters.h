#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

// Parameter IDs are permanent: never rename, reuse or change the meaning/range of one in place
// (see shared/rba/README.md, "Saved sessions stay compatible").
namespace ParamID
{
    inline constexpr auto drive      = "drive";      // dB into the clipper
    inline constexpr auto ceiling    = "ceiling";    // dB, highest output level
    inline constexpr auto shape      = "shape";      // %: 0 hard .. 100 fully rounded
    inline constexpr auto warmth     = "warmth";     // %: asymmetry (even harmonics)
    inline constexpr auto split      = "split";      // Transient / Body on
    inline constexpr auto transient  = "transient";  // dB: ceiling lowered during attacks
    inline constexpr auto body       = "body";       // dB: ceiling lowered between attacks
    inline constexpr auto speed      = "speed";      // ms: how long an attack lasts
    inline constexpr auto bands      = "bands";      // two-band split on
    inline constexpr auto crossover  = "crossover";  // Hz
    inline constexpr auto lowBand    = "lowBand";    // dB: low band's ceiling relative to Ceiling
    inline constexpr auto highBand   = "highBand";   // dB: high band's ceiling relative to Ceiling
    inline constexpr auto stereo     = "stereo";     // L/R or M/S
    inline constexpr auto mix        = "mix";        // %
    inline constexpr auto oversample = "oversample"; // real time: 1x .. 16x
    inline constexpr auto renderOs   = "renderOs";   // offline render: Same / 8x / 16x / 32x
    inline constexpr auto lock       = "lock";       // final sample-peak guard at the ceiling
    inline constexpr auto delta      = "delta";      // listen to what the clipper removes
    inline constexpr auto levelMatch = "levelMatch"; // take the Drive back out for listening
    inline constexpr auto zoneLink   = "zoneLink";   // Immersive: % how tightly the speaker zones clip together
    inline constexpr auto processLfe = "processLfe"; // Immersive: clip the LFE too (off = untouched)
}

namespace Choices
{
    inline const juce::StringArray& stereo()       { static const juce::StringArray s { "L/R", "M/S" }; return s; }
    inline const juce::StringArray& oversampling() { static const juce::StringArray o { "1x", "2x", "4x", "8x", "16x" }; return o; }
    inline const juce::StringArray& renderOs()     { static const juce::StringArray o { "Same", "8x", "16x", "32x" }; return o; }
    inline int renderStages (int index)            { static const int s[] = { -1, 3, 4, 5 }; return s[juce::jlimit (0, 3, index)]; }
}

// How the Shape knob reads in words (the panel and the transfer graph).
inline juce::String shapeName (float shapePercent)
{
    if (shapePercent < 4.0f)  return "Hard";
    if (shapePercent < 30.0f) return "Crisp";
    if (shapePercent < 55.0f) return "Smooth";
    if (shapePercent < 80.0f) return "Round";
    return "Saturate";
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
