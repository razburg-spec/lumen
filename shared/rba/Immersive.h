#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>

// Multichannel ("Immersive") support shared by the Pro Partner Pack plugins.
//
// The same plugin runs on mono, stereo and every speaker layout from 5.0 up to 9.1.6. Each channel
// belongs to a zone: Front (L C R and the wides), Surround (sides and rears), Top (all heights) or
// LFE. Gain reduction is worked out per zone and then pulled together by Zone Link:
//   100% = one gain for every channel (the image never moves, the safe default for a master),
//     0% = each zone on its own (a loud top layer no longer ducks the front).
// The LFE channel is left alone unless the plugin is told to process it, and then it is its own zone.
// Mono and stereo are a single Front zone, so they behave exactly as before.
JUCE_BEGIN_IGNORE_WARNINGS_GCC_LIKE ("-Wswitch-enum")
JUCE_BEGIN_IGNORE_WARNINGS_MSVC (4061)

namespace rba::immersive
{
    constexpr int maxChannels = 16;
    enum Zone : int { front = 0, surround = 1, top = 2, lfe = 3 };
    constexpr int numZones = 4;

    inline Zone zoneOf (juce::AudioChannelSet::ChannelType t)
    {
        using CT = juce::AudioChannelSet::ChannelType;
        switch (t)
        {
            case CT::LFE: case CT::LFE2: return lfe;
            case CT::leftSurround: case CT::rightSurround: case CT::centreSurround:
            case CT::leftSurroundSide: case CT::rightSurroundSide:
            case CT::leftSurroundRear: case CT::rightSurroundRear:
                return surround;
            case CT::topFrontLeft: case CT::topFrontCentre: case CT::topFrontRight:
            case CT::topMiddle: case CT::topSideLeft: case CT::topSideRight:
            case CT::topRearLeft: case CT::topRearCentre: case CT::topRearRight:
            case CT::proximityLeft: case CT::proximityRight:   // JUCE's names for ITU top-middle pairs
            case CT::bottomFrontLeft: case CT::bottomFrontCentre: case CT::bottomFrontRight:
                return top;
            default:
                return front;
        }
    }

    // ITU-R BS.1770-4 channel weighting: 1.41 for loudspeakers below 30 degrees of elevation between
    // 60 and 120 degrees of azimuth (the surrounds and sides), LFE not measured, 1.0 for the rest.
    inline float loudnessWeight (juce::AudioChannelSet::ChannelType t)
    {
        using CT = juce::AudioChannelSet::ChannelType;
        switch (t)
        {
            case CT::LFE: case CT::LFE2: return 0.0f;
            case CT::leftSurround: case CT::rightSurround:
            case CT::leftSurroundSide: case CT::rightSurroundSide:
            case CT::wideLeft: case CT::wideRight:
                return 1.41f;
            default:
                return 1.0f;
        }
    }

    inline juce::String shortName (juce::AudioChannelSet::ChannelType t)
    {
        using CT = juce::AudioChannelSet::ChannelType;
        switch (t)
        {
            case CT::left: return "L";            case CT::right: return "R";          case CT::centre: return "C";
            case CT::LFE: return "LFE";           case CT::LFE2: return "LFE2";
            case CT::leftSurround: return "Ls";   case CT::rightSurround: return "Rs";
            case CT::leftSurroundSide: return "Lss"; case CT::rightSurroundSide: return "Rss";
            case CT::leftSurroundRear: return "Lsr"; case CT::rightSurroundRear: return "Rsr";
            case CT::wideLeft: return "Lw";       case CT::wideRight: return "Rw";
            case CT::topFrontLeft: return "Ltf";  case CT::topFrontRight: return "Rtf";  case CT::topFrontCentre: return "Ctf";
            case CT::topSideLeft: return "Lts";   case CT::topSideRight: return "Rts";   case CT::topMiddle: return "Tc";
            case CT::topRearLeft: return "Ltr";   case CT::topRearRight: return "Rtr";   case CT::topRearCentre: return "Ctr";
            case CT::proximityLeft: return "Ltm"; case CT::proximityRight: return "Rtm";
            default: return juce::AudioChannelSet::getAbbreviatedChannelTypeName (t);
        }
    }

    // Every layout the pack accepts, in the order a host should be offered them.
    inline const juce::Array<juce::AudioChannelSet>& supportedSets()
    {
        using S = juce::AudioChannelSet;
        static const juce::Array<S> sets {
            S::mono(), S::stereo(),
            S::create5point0(), S::create5point1(),
            S::create7point0(), S::create7point1(),
            S::create5point0point2(), S::create5point1point2(), S::create5point0point4(), S::create5point1point4(),
            S::create7point0point2(), S::create7point1point2(), S::create7point0point4(), S::create7point1point4(),
            S::create7point0point6(), S::create7point1point6(),
            S::create9point0point4(), S::create9point1point4(), S::create9point0point6(), S::create9point1point6()
        };
        return sets;
    }

    inline bool isSupported (const juce::AudioChannelSet& s)
    {
        return supportedSets().contains (s);
    }

    // What the DSP needs to know about the layout. Built on the message thread, copied to the engine
    // in prepare (never changes while audio runs).
    struct Layout
    {
        int numChannels = 2;
        std::array<int, maxChannels> zone {};          // Zone per channel
        std::array<float, maxChannels> weight {};      // BS.1770 weight per channel
        std::array<juce::String, maxChannels> names;
        int left = 0, right = 1;                       // the front pair (for stereo-only stages and the correlation meter)
        juce::String description = "Stereo";

        bool isImmersive() const { return numChannels > 2; }
        bool hasLfe() const
        {
            for (int c = 0; c < numChannels; ++c) if (zone[(size_t) c] == lfe) return true;
            return false;
        }
        bool hasZone (int z) const
        {
            for (int c = 0; c < numChannels; ++c) if (zone[(size_t) c] == z) return true;
            return false;
        }

        static Layout stereo() { return fromChannelSet (juce::AudioChannelSet::stereo()); }

        static Layout fromChannelSet (const juce::AudioChannelSet& set)
        {
            Layout l;
            l.numChannels = juce::jlimit (1, maxChannels, set.size());
            l.zone.fill (front);
            l.weight.fill (1.0f);
            l.left = 0;
            l.right = l.numChannels > 1 ? 1 : 0;
            for (int c = 0; c < l.numChannels; ++c)
            {
                const auto t = set.getTypeOfChannel (c);
                l.zone[(size_t) c] = l.numChannels <= 2 ? front : zoneOf (t);
                l.weight[(size_t) c] = l.numChannels <= 2 ? 1.0f : loudnessWeight (t);
                l.names[(size_t) c] = l.numChannels == 1 ? juce::String ("M") : shortName (t);
                if (t == juce::AudioChannelSet::left)  l.left = c;
                if (t == juce::AudioChannelSet::right) l.right = c;
            }
            l.description = describe (set);
            return l;
        }

        static juce::String describe (const juce::AudioChannelSet& set)
        {
            using S = juce::AudioChannelSet;
            if (set == S::mono()) return "Mono";
            if (set == S::stereo()) return "Stereo";
            struct Named { S s; const char* n; };
            static const Named named[] = {
                { S::create5point0(), "5.0" }, { S::create5point1(), "5.1" }, { S::create7point0(), "7.0" }, { S::create7point1(), "7.1" },
                { S::create5point0point2(), "5.0.2" }, { S::create5point1point2(), "5.1.2" }, { S::create5point0point4(), "5.0.4" }, { S::create5point1point4(), "5.1.4" },
                { S::create7point0point2(), "7.0.2" }, { S::create7point1point2(), "7.1.2" }, { S::create7point0point4(), "7.0.4" }, { S::create7point1point4(), "7.1.4" },
                { S::create7point0point6(), "7.0.6" }, { S::create7point1point6(), "7.1.6" },
                { S::create9point0point4(), "9.0.4" }, { S::create9point1point4(), "9.1.4" }, { S::create9point0point6(), "9.0.6" }, { S::create9point1point6(), "9.1.6" } };
            for (auto& n : named)
                if (n.s == set) return n.n;
            return juce::String (set.size()) + " ch";
        }
    };

    // Zone Link: turns the reduction each zone asks for (dB, positive) into what each zone gets.
    // link 1 = all zones take the largest request; 0 = each zone keeps its own. In between, every zone
    // takes at least link x the largest request (in dB), so the zones never drift far apart.
    // LFE joins the others only when it is processed (lfeActive); otherwise it gets no reduction.
    inline void linkZones (std::array<float, numZones>& req, float link, bool lfeActive)
    {
        float maxReq = 0.0f;
        for (int z = 0; z < numZones; ++z)
            if (z != lfe || lfeActive)
                maxReq = std::max (maxReq, req[(size_t) z]);
        const float floorDb = juce::jlimit (0.0f, 1.0f, link) * maxReq;
        for (int z = 0; z < numZones; ++z)
            req[(size_t) z] = (z == lfe && ! lfeActive) ? 0.0f : std::max (req[(size_t) z], floorDb);
    }
}

JUCE_END_IGNORE_WARNINGS_MSVC
JUCE_END_IGNORE_WARNINGS_GCC_LIKE
