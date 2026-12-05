#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

// Parameter IDs are permanent: never rename, reuse or change the meaning/range of one in place
// (see shared/rba/README.md, "Saved sessions stay compatible").
namespace ParamID
{
    inline constexpr auto mode        = "mode";        // Glass / Ember
    inline constexpr auto input       = "input";       // dB of drive into the limiter
    inline constexpr auto ceiling     = "ceiling";     // dB (dBTP with True Peak on)
    inline constexpr auto truePeak    = "truePeak";    // ITU-R BS.1770 true-peak ceiling
    inline constexpr auto release     = "release";     // ms
    inline constexpr auto autoRelease = "autoRelease"; // program-dependent release
    inline constexpr auto lookahead   = "lookahead";   // ms
    inline constexpr auto soft        = "soft";        // S-shaped (soft) look-ahead envelope
    inline constexpr auto bassProtect = "bassProtect"; // % of the low band's share of the reduction
    inline constexpr auto bassFreq    = "bassFreq";    // Hz, Bass Protect split
    inline constexpr auto warmth      = "warmth";      // %, Ember only
    inline constexpr auto width       = "width";       // % stereo width
    inline constexpr auto monoBass    = "monoBass";    // Hz, 20 = off
    inline constexpr auto oversample  = "oversample";  // real time: 1x .. 16x
    inline constexpr auto renderOs    = "renderOs";    // offline render: Same / 8x / 16x / 32x
    inline constexpr auto phase       = "phase";       // Linear / Minimum (oversampling filters)
    inline constexpr auto delta       = "delta";       // listen to what the limiter removes
    inline constexpr auto levelMatch  = "levelMatch";  // undo the Input gain for listening
    inline constexpr auto dither      = "dither";      // Off / 24 / 20 / 16 bit
    inline constexpr auto target      = "target";      // loudness target for the meter and the assistant
    // Immersive (multichannel buses only; no effect on mono / stereo):
    inline constexpr auto zoneLink    = "zoneLink";    // % : 100 = one gain for every zone, 0 = zones on their own
    inline constexpr auto processLfe  = "processLfe";  // LFE limited too (off: passes untouched)
}

namespace Choices
{
    inline const juce::StringArray& modes()        { static const juce::StringArray m { "Glass", "Ember" }; return m; }
    inline const juce::StringArray& oversampling() { static const juce::StringArray o { "1x", "2x", "4x", "8x", "16x" }; return o; }
    inline const juce::StringArray& renderOs()     { static const juce::StringArray o { "Same", "8x", "16x", "32x" }; return o; }
    inline int renderStages (int index)            { static const int s[] = { -1, 3, 4, 5 }; return s[juce::jlimit (0, 3, index)]; }
    inline const juce::StringArray& phases()       { static const juce::StringArray p { "Linear", "Minimum" }; return p; }
    inline const juce::StringArray& dither()       { static const juce::StringArray d { "Off", "24 bit", "20 bit", "16 bit" }; return d; }
    inline int ditherBits (int index)              { static const int b[] = { 0, 24, 20, 16 }; return b[juce::jlimit (0, 3, index)]; }

    struct Target { const char* name; float lufs; float ceiling; };
    inline const std::vector<Target>& targets()
    {
        static const std::vector<Target> t {
            { "Streaming -14", -14.0f, -1.0f }, { "Apple Music -16", -16.0f, -1.0f }, { "Podcast -16", -16.0f, -1.0f },
            { "Loud Master -9", -9.0f, -0.5f }, { "Club -7", -7.0f, -0.3f }, { "Broadcast EBU -23", -23.0f, -1.0f },
            { "Broadcast US -24", -24.0f, -2.0f },
            // Appended (never insert above: sessions store the index).
            { "Immersive -18", -18.0f, -1.0f } };
        return t;
    }
    inline juce::StringArray targetNames()
    {
        juce::StringArray s;
        for (auto& t : targets()) s.add (t.name);
        return s;
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
