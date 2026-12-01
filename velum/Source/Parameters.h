#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

// Parameter IDs are permanent: never rename, reuse or change the meaning/range of one in place
// (see shared/rba/README.md, "Saved sessions stay compatible").
namespace ParamID
{
    inline constexpr auto mode        = "mode";        // Single / Dual / Sense
    inline constexpr auto amount      = "amount";      // % how hard sibilance is reduced (0 = nothing happens)
    inline constexpr auto singleFreq  = "singleFreq";  // Hz, Single band centre
    inline constexpr auto singleWidth = "singleWidth"; // octaves
    inline constexpr auto singleRange = "singleRange"; // dB, deepest cut
    inline constexpr auto wide        = "wide";        // Single: reduce the whole voice instead of only the band
    inline constexpr auto shFreq      = "shFreq";      // Hz, Dual low band ("Sh")
    inline constexpr auto shWidth     = "shWidth";
    inline constexpr auto shRange     = "shRange";
    inline constexpr auto sFreq       = "sFreq";       // Hz, Dual high band ("S")
    inline constexpr auto sWidth      = "sWidth";
    inline constexpr auto sRange      = "sRange";
    inline constexpr auto senseRange  = "senseRange";  // dB, deepest cut of the strongest learned band
    inline constexpr auto speed       = "speed";       // % fast .. smooth
    inline constexpr auto character   = "character";   // % soft .. precise
    inline constexpr auto follow      = "follow";      // % how far each band may track the sibilant's real peak
    inline constexpr auto lookahead   = "lookahead";   // ms
    inline constexpr auto mix         = "mix";         // %
    inline constexpr auto output      = "output";      // dB
    inline constexpr auto listen      = "listen";      // Delta: hear only what is removed (shown as DELTA)
    inline constexpr auto stereo      = "stereo";      // Linked / Mid-Side
    inline constexpr auto phase       = "phase";       // Zero Latency / Natural / Linear

    // Per band slot (1..6; Single uses 1, Dual 1 = Sh and 2 = S, Sense 1..6 low to high). Added in 0.2.0.
    inline juce::String solo (int band)   { return "solo" + juce::String (band + 1); }    // hear this band
    inline juce::String bypass (int band) { return "bypass" + juce::String (band + 1); }  // this band does nothing
    inline juce::String senseShift (int band) { return "senseShift" + juce::String (band + 1); }  // semitones, moves a Sense band from where Learn put it
}

namespace Choices
{
    inline const juce::StringArray& modes()   { static const juce::StringArray m { "Single", "Dual", "Sense" }; return m; }
    inline const juce::StringArray& stereo()  { static const juce::StringArray s { "Linked", "Mid-Side" }; return s; }
    inline const juce::StringArray& phases()  { static const juce::StringArray p { "Zero Latency", "Natural", "Linear" }; return p; }
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
