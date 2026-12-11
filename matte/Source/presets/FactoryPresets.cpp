#include "FactoryPresets.h"

namespace
{
    PresetSetting v (const char* id, float value)        { return { id, value, nullptr }; }
    PresetSetting c (const char* id, const char* label)  { return { id, 0.0f, label }; }

    std::vector<FactoryPreset> build()
    {
        // Every preset starts from the defaults: Depth 6 dB, Focus 35, Speed 50, Range 300 Hz - 16 kHz,
        // Balance even, all protections on, Natural phase, Link, Mix 100 %, Auto Gain on.
        // Choice parameters by label: phase, stereo, learnLength.
        return {
            // Vocals: the main target. Run Learn on the singer for the best result.
            { "Vocals", "Lead Vocal Soften",      { v ("depth", 6.0f), v ("focus", 35), v ("speed", 45), v ("rangeLow", 600) } },
            { "Vocals", "Lead Vocal Gentle",      { v ("depth", 3.5f), v ("focus", 55), v ("speed", 65), v ("rangeLow", 800) } },
            { "Vocals", "Harsh Singer Rescue",    { v ("depth", 10.0f), v ("focus", 25), v ("speed", 30), v ("rangeLow", 900), v ("balance", 60) } },
            { "Vocals", "Nasal Honk Tamer",       { v ("depth", 6.0f), v ("focus", 30), v ("speed", 50), v ("rangeLow", 500), v ("rangeHigh", 2500),
                                                    v ("brightnessKeep", 0) } },
            { "Vocals", "Boxy Room Cleanup",      { v ("depth", 5.0f), v ("focus", 40), v ("speed", 70), v ("rangeLow", 200), v ("rangeHigh", 1200),
                                                    v ("balance", 75), v ("brightnessKeep", 0) } },
            { "Vocals", "Backing Vocals",         { v ("depth", 7.0f), v ("focus", 50), v ("speed", 55), v ("rangeLow", 700), c ("stereo", "Mid-Side") } },
            { "Vocals", "Rap Vocal",              { v ("depth", 6.0f), v ("focus", 35), v ("speed", 25), v ("rangeLow", 700) } },
            { "Vocals", "Live Monitoring",        { v ("depth", 5.0f), v ("focus", 40), v ("speed", 40), v ("rangeLow", 800), c ("phase", "Live") } },

            // Instruments
            { "Instruments", "Acoustic Guitar",   { v ("depth", 5.0f), v ("focus", 40), v ("speed", 45), v ("rangeLow", 400), v ("transientProtect", 1) } },
            { "Instruments", "Distorted Guitar",  { v ("depth", 6.0f), v ("focus", 45), v ("speed", 60), v ("rangeLow", 1200), v ("rangeHigh", 8000),
                                                    v ("toneProtect", 0) } },
            { "Instruments", "Piano Ring",        { v ("depth", 4.0f), v ("focus", 30), v ("speed", 70), v ("rangeLow", 250), v ("toneProtect", 0) } },
            { "Instruments", "Brass Bite",        { v ("depth", 5.0f), v ("focus", 45), v ("speed", 50), v ("rangeLow", 1000) } },
            { "Instruments", "Cymbals Smooth",    { v ("depth", 6.0f), v ("focus", 60), v ("speed", 35), v ("rangeLow", 3000), v ("rangeHigh", 18000),
                                                    v ("toneProtect", 0) } },

            // Buses
            { "Buses", "Vocal Bus",               { v ("depth", 4.0f), v ("focus", 50), v ("speed", 60), v ("rangeLow", 700) } },
            { "Buses", "Drum Bus",                { v ("depth", 4.0f), v ("focus", 55), v ("speed", 40), v ("rangeLow", 1500), v ("toneProtect", 0) } },
            { "Buses", "Guitar Bus",              { v ("depth", 4.5f), v ("focus", 50), v ("speed", 60), v ("rangeLow", 1000), v ("toneProtect", 0) } },
            { "Buses", "Mix Bus Polish",          { v ("depth", 2.5f), v ("focus", 65), v ("speed", 80), v ("rangeLow", 1000), v ("toneProtect", 0),
                                                    c ("phase", "Linear") } },

            // Master: light touches, linear phase, mid-side so the centre and the sides are treated apart.
            { "Master", "Master Gentle",          { v ("depth", 2.0f), v ("focus", 70), v ("speed", 85), v ("rangeLow", 1500), v ("toneProtect", 0),
                                                    c ("phase", "Linear"), c ("stereo", "Mid-Side") } },
            { "Master", "Master Harshness Fix",   { v ("depth", 3.5f), v ("focus", 55), v ("speed", 70), v ("rangeLow", 2000), v ("rangeHigh", 10000),
                                                    v ("toneProtect", 0), c ("phase", "Linear"), c ("stereo", "Mid-Side") } },
            { "Master", "Master Bright Mix Calm", { v ("depth", 3.0f), v ("focus", 60), v ("speed", 75), v ("rangeLow", 4000), v ("toneProtect", 0),
                                                    v ("brightnessKeep", 0), c ("phase", "Linear") } },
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
        if (p == nullptr)
            continue;

        float plain = s.value;
        if (s.choice != nullptr)
        {
            auto* choice = dynamic_cast<juce::AudioParameterChoice*> (p);
            if (choice == nullptr)
                continue;
            const int index = choice->choices.indexOf (s.choice);
            if (index < 0)
                continue;   // label not available in this build: keep the default
            plain = (float) index;
        }
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (plain));
        p->endChangeGesture();
    }
}
