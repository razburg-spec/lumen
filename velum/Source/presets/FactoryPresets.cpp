#include "FactoryPresets.h"

namespace
{
    PresetSetting v (const char* id, float value)        { return { id, value, nullptr }; }
    PresetSetting c (const char* id, const char* label)  { return { id, 0.0f, label }; }

    std::vector<FactoryPreset> build()
    {
        // Every preset starts from the defaults: Sense, Amount 0 %, Speed / Character / Follow 50 %,
        // Lookahead 3 ms, Natural phase, Linked stereo. Choice parameters by label: mode, stereo, phase.
        return {
            // Sense: Velum learns the singer and places its own bands.
            { "Sense", "Gentle Polish",        { v ("amount", 30), v ("senseRange", 6), v ("speed", 60), v ("character", 35) } },
            { "Sense", "Natural Vocal",        { v ("amount", 45), v ("senseRange", 9) } },
            { "Sense", "Firm Control",         { v ("amount", 60), v ("senseRange", 12), v ("character", 65) } },
            { "Sense", "Harsh Singer Rescue",  { v ("amount", 75), v ("senseRange", 16), v ("character", 75), v ("follow", 70), v ("speed", 35) } },
            { "Sense", "Transparent Linear",   { v ("amount", 50), v ("senseRange", 10), c ("phase", "Linear"), v ("lookahead", 4.0f) } },
            { "Sense", "Tracking (No Latency)",{ v ("amount", 45), v ("senseRange", 9), c ("phase", "Zero Latency"), v ("speed", 30) } },

            // Voices: starting points by voice type.
            { "Voices", "Female Pop Lead",     { v ("amount", 55), v ("senseRange", 10), v ("speed", 45), v ("character", 60) } },
            { "Voices", "Male Pop Lead",       { c ("mode", "Dual"), v ("amount", 50), v ("shFreq", 3800), v ("sFreq", 6500), v ("shRange", 8), v ("sRange", 10) } },
            { "Voices", "Rap Vocal",           { c ("mode", "Dual"), v ("amount", 60), v ("shFreq", 4200), v ("sFreq", 7200), v ("speed", 30), v ("character", 65) } },
            { "Voices", "Breathy Close Mic",   { v ("amount", 50), v ("senseRange", 11), v ("speed", 60), v ("character", 40), v ("follow", 60) } },
            { "Voices", "Bright Soprano",      { c ("mode", "Dual"), v ("amount", 55), v ("shFreq", 5200), v ("sFreq", 9000), v ("sRange", 12) } },
            { "Voices", "Backing Vocals Bus",  { v ("amount", 65), v ("senseRange", 12), v ("speed", 55), c ("stereo", "Mid-Side") } },

            // Classic: one band, set by hand.
            { "Classic", "Classic Split 6.5k", { c ("mode", "Single"), v ("amount", 50), v ("singleFreq", 6500), v ("singleWidth", 0.8f), v ("singleRange", 10) } },
            { "Classic", "Classic Wide 5k",    { c ("mode", "Single"), v ("amount", 45), v ("singleFreq", 5000), v ("singleWidth", 1.2f), v ("wide", 1), v ("singleRange", 8) } },
            { "Classic", "Sh Tamer",           { c ("mode", "Single"), v ("amount", 50), v ("singleFreq", 3800), v ("singleWidth", 0.7f), v ("singleRange", 9) } },
            { "Classic", "Air Taming 10k",     { c ("mode", "Single"), v ("amount", 40), v ("singleFreq", 10000), v ("singleWidth", 0.9f), v ("singleRange", 8), v ("speed", 60) } },
            { "Classic", "Dual Sh + S",        { c ("mode", "Dual"), v ("amount", 50) } },

            // Beyond vocals.
            { "Beyond Vocals", "Hi-Hat Softener",   { c ("mode", "Single"), v ("amount", 40), v ("singleFreq", 8500), v ("singleWidth", 1.0f), v ("singleRange", 6), v ("speed", 20) } },
            { "Beyond Vocals", "Acoustic Guitar Zing", { c ("mode", "Single"), v ("amount", 35), v ("singleFreq", 4500), v ("singleWidth", 0.6f), v ("singleRange", 6) } },
            { "Beyond Vocals", "Mix Bus Sibilance", { v ("amount", 30), v ("senseRange", 5), v ("speed", 60), v ("character", 30), c ("stereo", "Mid-Side"), c ("phase", "Linear") } },
            { "Beyond Vocals", "Podcast Voice",     { v ("amount", 55), v ("senseRange", 10), v ("speed", 55) } },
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
