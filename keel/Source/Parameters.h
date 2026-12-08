#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>

// Parameter IDs are permanent: never rename, reuse or change the meaning/range of one in place
// (see shared/rba/README.md, "Saved sessions stay compatible").
namespace ParamID
{
    // This instance only.
    inline constexpr auto role       = "role";        // Kick / Bass
    inline constexpr auto pair       = "pair";        // A..D: which kick links to which bass
    inline constexpr auto delta      = "delta";       // listen to what Keel takes away on this track

    // Shared by every instance of a pair: moving one on the kick moves it on the bass and back.
    inline constexpr auto balance    = "balance";     // -100 kick .. +100 bass, constant total level
    inline constexpr auto kickLevel  = "kickLevel";   // dB
    inline constexpr auto bassLevel  = "bassLevel";   // dB
    inline constexpr auto subOwner   = "subOwner";    // Kick / Shared / Bass: who holds the lowest octave
    inline constexpr auto crossover  = "crossover";   // Hz, where the sub ends
    inline constexpr auto subDepth   = "subDepth";    // dB, how far the other one steps back below the crossover
    inline constexpr auto carve      = "carve";       // %, how deep the bass makes room under each kick
    inline constexpr auto punch      = "punch";       // %, how short the room is, and the kick's attack
    inline constexpr auto bassInvert = "bassInvert";  // flip the bass polarity
    inline constexpr auto monoBelow  = "monoBelow";   // Hz, the bass is mono below this (20 = off)
}

namespace Choices
{
    inline const juce::StringArray& roles()     { static const juce::StringArray r { "Kick", "Bass" }; return r; }
    inline const juce::StringArray& pairs()     { static const juce::StringArray p { "A", "B", "C", "D" }; return p; }
    inline const juce::StringArray& subOwners() { static const juce::StringArray s { "Kick", "Shared", "Bass" }; return s; }
}

// The parameters a pair shares, in a fixed order (their index in KeelLink::PairState::values).
// Append only.
inline const std::array<const char*, 10>& sharedParamIDs()
{
    static const std::array<const char*, 10> ids { ParamID::balance, ParamID::kickLevel, ParamID::bassLevel, ParamID::subOwner,
                                                   ParamID::crossover, ParamID::subDepth, ParamID::carve, ParamID::punch,
                                                   ParamID::bassInvert, ParamID::monoBelow };
    return ids;
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
