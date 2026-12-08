#include "FactoryPresets.h"
#include "../Parameters.h"

namespace
{
    PresetSetting v (const char* id, float value)        { return { id, value, nullptr }; }
    PresetSetting c (const char* id, const char* label)  { return { id, 0.0f, label }; }

    // What the track is and which pair it belongs to never change with a preset or Reset.
    bool isIdentity (const juce::String& id) { return id == ParamID::role || id == ParamID::pair; }

    std::vector<FactoryPreset> build()
    {
        // Every preset starts from the defaults: Balance even, levels 0 dB, Sub shared at 90 Hz,
        // Sub Depth 6 dB, Carve 40 %, Punch 50 %, polarity normal, Bass Mono off.
        // Load it on either track: the pair follows.
        return {
            { "Start", "Gentle Room",            { v ("carve", 30), v ("punch", 40) } },
            { "Start", "Clear Separation",       { v ("carve", 60), v ("punch", 55), c ("subOwner", "Kick"), v ("subDepth", 4) } },
            { "Start", "Bass Leads",             { v ("carve", 25), v ("punch", 35), c ("subOwner", "Bass"), v ("subDepth", 5), v ("balance", 25) } },
            { "Start", "Kick Leads",             { v ("carve", 55), v ("punch", 65), c ("subOwner", "Kick"), v ("subDepth", 6), v ("balance", -25) } },

            { "Rock & Live", "Rock Kick & DI Bass",   { v ("carve", 35), v ("punch", 60), v ("crossover", 80), v ("monoBelow", 100) } },
            { "Rock & Live", "Metal Tight Low End",   { v ("carve", 55), v ("punch", 85), c ("subOwner", "Kick"), v ("crossover", 90), v ("subDepth", 6),
                                                        v ("monoBelow", 120) } },
            { "Rock & Live", "Funk Open Bass",        { v ("carve", 25), v ("punch", 50), c ("subOwner", "Bass"), v ("crossover", 70), v ("subDepth", 3) } },
            { "Rock & Live", "Acoustic Session",      { v ("carve", 20), v ("punch", 30), v ("crossover", 70) } },

            { "Pop", "Pop Punch",                { v ("carve", 50), v ("punch", 70), c ("subOwner", "Kick"), v ("subDepth", 4), v ("monoBelow", 120) } },
            { "Pop", "Pop Warm Bottom",          { v ("carve", 35), v ("punch", 40), c ("subOwner", "Bass"), v ("subDepth", 4), v ("monoBelow", 110) } },
            { "Pop", "Ballad Soft Low End",      { v ("carve", 25), v ("punch", 20), v ("crossover", 80), v ("monoBelow", 100) } },

            { "Hip-Hop & 808", "808 Owns The Sub",     { v ("carve", 70), v ("punch", 75), c ("subOwner", "Bass"), v ("crossover", 70), v ("subDepth", 9),
                                                         v ("monoBelow", 140) } },
            { "Hip-Hop & 808", "Boom Bap",             { v ("carve", 45), v ("punch", 60), c ("subOwner", "Kick"), v ("crossover", 85), v ("monoBelow", 120) } },
            { "Hip-Hop & 808", "Trap Kick Over 808",   { v ("carve", 85), v ("punch", 90), c ("subOwner", "Bass"), v ("crossover", 65), v ("subDepth", 6),
                                                         v ("monoBelow", 150) } },

            { "Electronic", "House Pump-Free",       { v ("carve", 65), v ("punch", 60), c ("subOwner", "Kick"), v ("crossover", 100), v ("subDepth", 8),
                                                       v ("monoBelow", 150) } },
            { "Electronic", "Techno Rumble",         { v ("carve", 75), v ("punch", 45), c ("subOwner", "Kick"), v ("crossover", 110), v ("subDepth", 10),
                                                       v ("monoBelow", 160) } },
            { "Electronic", "DnB Sub Bass",          { v ("carve", 70), v ("punch", 85), c ("subOwner", "Bass"), v ("crossover", 80), v ("subDepth", 8),
                                                       v ("monoBelow", 150) } },
        };
    }
}

const std::vector<FactoryPreset>& getFactoryPresets()
{
    static const auto presets = build();
    return presets;
}

juce::StringArray getPresetCategories()
{
    juce::StringArray cats;
    for (const auto& p : getFactoryPresets())
        cats.addIfNotAlreadyThere (p.category);
    return cats;
}

void resetToDefaults (juce::AudioProcessorValueTreeState& state)
{
    for (auto* p : state.processor.getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
        {
            if (isIdentity (rp->getParameterID()))
                continue;
            rp->beginChangeGesture();
            rp->setValueNotifyingHost (rp->getDefaultValue());
            rp->endChangeGesture();
        }
}

void applyFactoryPreset (juce::AudioProcessorValueTreeState& state, const FactoryPreset& preset)
{
    resetToDefaults (state);
    for (const auto& s : preset.settings)
    {
        auto* p = state.getParameter (s.id);
        if (p == nullptr || isIdentity (s.id))
            continue;

        float plain = s.value;
        if (s.choice != nullptr)
        {
            auto* choice = dynamic_cast<juce::AudioParameterChoice*> (p);
            if (choice == nullptr)
                continue;
            const int index = choice->choices.indexOf (s.choice);
            if (index < 0)
                continue;
            plain = (float) index;
        }
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (plain));
        p->endChangeGesture();
    }
}
