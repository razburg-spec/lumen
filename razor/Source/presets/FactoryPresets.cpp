#include "FactoryPresets.h"

namespace
{
    PresetSetting v (const char* id, float value)        { return { id, value, nullptr }; }
    PresetSetting c (const char* id, const char* label)  { return { id, 0.0f, label }; }

    std::vector<FactoryPreset> build()
    {
        // Every preset starts from the defaults: Drive 0, Ceiling 0 dB, Shape 20% (Crisp), Warmth 0, Mix 100%,
        // Transient / Body and Split Bands off, L/R, 4x (16x offline), Lock on.
        // Choice parameters by label: stereo, oversample, renderOs.
        return {
            // Classic Styles: the familiar clipper characters, described by how they behave.
            { "Classic Styles", "Mastering Clean Clip",   { v ("drive", 3.0f), v ("ceiling", -0.3f), v ("shape", 12), c ("oversample", "8x"), c ("renderOs", "32x") } },
            { "Classic Styles", "Hard Digital Edge",      { v ("drive", 5.0f), v ("ceiling", -0.3f), v ("shape", 0) } },
            { "Classic Styles", "Soft Knee Glue",         { v ("drive", 4.0f), v ("ceiling", -0.5f), v ("shape", 45) } },
            { "Classic Styles", "Tape Round",             { v ("drive", 5.0f), v ("ceiling", -1.0f), v ("shape", 70), v ("warmth", 25) } },
            { "Classic Styles", "Valve Push",             { v ("drive", 6.0f), v ("ceiling", -1.0f), v ("shape", 60), v ("warmth", 70) } },
            { "Classic Styles", "Germanium Grit",         { v ("drive", 8.0f), v ("ceiling", -1.0f), v ("shape", 30), v ("warmth", 90) } },
            { "Classic Styles", "Console Overs",          { v ("drive", 4.0f), v ("ceiling", -0.2f), v ("shape", 25), v ("warmth", 15) } },
            { "Classic Styles", "Two-Stage Style",        { v ("drive", 6.0f), v ("ceiling", -0.5f), v ("shape", 35), v ("bands", 1), v ("lowBand", -3.0f), v ("highBand", -3.0f) } },
            { "Classic Styles", "Saturator",              { v ("drive", 9.0f), v ("ceiling", -2.0f), v ("shape", 100), v ("warmth", 40), v ("mix", 70) } },

            // Master: loudness before the limiter.
            { "Master", "Before the Limiter -2 dB",       { v ("drive", 2.0f), v ("ceiling", 0.0f), v ("shape", 15) } },
            { "Master", "Before the Limiter -4 dB",       { v ("drive", 4.0f), v ("ceiling", 0.0f), v ("shape", 18), c ("oversample", "8x") } },
            { "Master", "Loud and Clean",                 { v ("drive", 5.0f), v ("ceiling", -0.3f), v ("shape", 20), v ("bands", 1), v ("crossover", 120), v ("lowBand", 3.0f), v ("highBand", -2.0f) } },
            { "Master", "Keep the 808 Clean",             { v ("drive", 4.0f), v ("ceiling", -0.3f), v ("split", 1), v ("transient", 4.0f), v ("body", 0.0f), v ("speed", 10) } },
            { "Master", "Shave Only the Snare",           { v ("drive", 2.0f), v ("ceiling", -0.3f), v ("split", 1), v ("transient", 5.0f), v ("speed", 6) } },
            { "Master", "Centre Clip M/S",                { v ("drive", 4.0f), v ("ceiling", -0.3f), c ("stereo", "M/S") } },
            { "Master", "Gentle Peak Shaver",             { v ("drive", 1.5f), v ("ceiling", -0.5f), v ("shape", 40) } },
            { "Master", "Club Volume",                    { v ("drive", 7.0f), v ("ceiling", -0.2f), v ("shape", 10), v ("bands", 1), v ("crossover", 100), v ("lowBand", -2.0f), v ("highBand", -2.0f),
                                                            c ("oversample", "8x") } },

            // Drums
            { "Drums", "Drum Bus Crunch",                 { v ("drive", 8.0f), v ("ceiling", -3.0f), v ("shape", 10), v ("warmth", 20), v ("mix", 80) } },
            { "Drums", "Snare Crack",                     { v ("drive", 6.0f), v ("ceiling", -2.0f), v ("shape", 0), v ("split", 1), v ("transient", 6.0f), v ("speed", 8) } },
            { "Drums", "Kick Weight",                     { v ("drive", 6.0f), v ("ceiling", -2.0f), v ("shape", 50), v ("split", 1), v ("body", 4.0f), v ("speed", 25) } },
            { "Drums", "Room Smash Parallel",             { v ("drive", 14.0f), v ("ceiling", -4.0f), v ("shape", 5), v ("mix", 35) } },
            { "Drums", "Tight Transients",                { v ("drive", 4.0f), v ("ceiling", -1.0f), v ("split", 1), v ("transient", 3.0f), v ("speed", 4) } },
            { "Drums", "Sustain Thickener",               { v ("drive", 5.0f), v ("ceiling", -1.0f), v ("shape", 65), v ("split", 1), v ("body", 6.0f), v ("speed", 15) } },

            // Bass
            { "Bass", "808 Glue",                         { v ("drive", 4.0f), v ("ceiling", -1.0f), v ("shape", 55), v ("warmth", 30) } },
            { "Bass", "808 Distortion",                   { v ("drive", 12.0f), v ("ceiling", -3.0f), v ("shape", 35), v ("warmth", 60) } },
            { "Bass", "Bass Growl",                       { v ("drive", 10.0f), v ("ceiling", -2.0f), v ("shape", 20), v ("bands", 1), v ("crossover", 200), v ("lowBand", 6.0f), v ("highBand", -6.0f) } },
            { "Bass", "Sub Control",                      { v ("drive", 3.0f), v ("ceiling", -1.0f), v ("shape", 60), v ("bands", 1), v ("crossover", 90), v ("lowBand", -3.0f), v ("highBand", 6.0f) } },

            // Instruments and vocals
            { "Instruments", "Guitar Bite",               { v ("drive", 6.0f), v ("ceiling", -2.0f), v ("shape", 30), v ("warmth", 45), v ("mix", 70) } },
            { "Instruments", "Synth Edge",                { v ("drive", 7.0f), v ("ceiling", -1.0f), v ("shape", 5) } },
            { "Instruments", "Vocal Presence",            { v ("drive", 3.0f), v ("ceiling", -3.0f), v ("shape", 70), v ("warmth", 35), v ("mix", 45) } },
            { "Instruments", "Piano Peak Catch",          { v ("drive", 2.0f), v ("ceiling", -1.0f), v ("shape", 50), v ("split", 1), v ("transient", 2.0f) } },

            // Genre starting points
            { "Genre", "Trap Master",                     { v ("drive", 5.0f), v ("ceiling", -0.3f), v ("split", 1), v ("transient", 3.0f), v ("bands", 1), v ("crossover", 100), v ("lowBand", 4.0f) } },
            { "Genre", "EDM Master",                      { v ("drive", 6.0f), v ("ceiling", -0.2f), v ("shape", 12), v ("bands", 1), v ("crossover", 120), v ("lowBand", -2.0f), v ("highBand", -2.0f),
                                                            c ("oversample", "8x") } },
            { "Genre", "Rock Density",                    { v ("drive", 5.0f), v ("ceiling", -0.5f), v ("shape", 35), v ("warmth", 20) } },
            { "Genre", "Metal Wall",                      { v ("drive", 7.0f), v ("ceiling", -0.5f), v ("shape", 25), c ("stereo", "M/S") } },
            { "Genre", "Lo-Fi Crush",                     { v ("drive", 12.0f), v ("ceiling", -4.0f), v ("shape", 80), v ("warmth", 80), v ("mix", 60), c ("oversample", "1x") } },
            { "Genre", "Pop Sheen",                       { v ("drive", 3.5f), v ("ceiling", -0.5f), v ("shape", 25), v ("split", 1), v ("transient", 2.0f) } },

            // Utility
            { "Utility", "Safety Ceiling -1 dB",          { v ("ceiling", -1.0f), v ("shape", 10) } },
            { "Utility", "Hear What Is Clipped",          { v ("drive", 6.0f), v ("delta", 1) } },
            { "Utility", "Level Matched A/B",             { v ("drive", 6.0f), v ("levelMatch", 1) } },
            { "Utility", "Low Latency 1x",                { v ("drive", 3.0f), v ("ceiling", -1.0f), v ("shape", 40), c ("oversample", "1x"), c ("renderOs", "Same") } },
            { "Utility", "Final Render 32x",              { v ("drive", 3.0f), v ("ceiling", -0.3f), c ("renderOs", "32x") } },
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
