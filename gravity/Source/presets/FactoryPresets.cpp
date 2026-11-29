#include "FactoryPresets.h"

namespace
{
    PresetSetting v (const char* id, float value)        { return { id, value, nullptr }; }
    PresetSetting c (const char* id, const char* label)  { return { id, 0.0f, label }; }

    std::vector<FactoryPreset> build()
    {
        // Choice parameters by label: mode, topology, ratio, attack (ms), releaseMode, syncNote, oversample.
        return {
            // Mix bus: the classic "mix into it" settings, 1 to 3 dB of gain reduction on a typical mix.
            { "Mix Bus", "Gentle Glue",        { c ("mode", "VCA"), c ("ratio", "2:1"), c ("attack", "30"), c ("releaseMode", "Auto"),
                                                 v ("threshold", -14), v ("detector", 30), v ("scHpf", 90), v ("makeup", 1.5f) } },
            { "Mix Bus", "Classic 4:1 Glue",   { c ("mode", "VCA"), c ("ratio", "4:1"), c ("attack", "30"), c ("releaseMode", "Auto"),
                                                 v ("threshold", -10), v ("detector", 25), v ("scHpf", 60), v ("makeup", 2.0f) } },
            { "Mix Bus", "Mix Into It",        { c ("mode", "VCA"), c ("ratio", "2:1"), c ("attack", "10"), c ("releaseMode", "Auto"),
                                                 v ("threshold", -18), v ("detector", 35), v ("scHpf", 100), v ("makeup", 2.0f) } },
            { "Mix Bus", "Punchy Mix Bus",     { c ("mode", "VCA"), c ("ratio", "4:1"), c ("attack", "10"), c ("releaseMode", "Sync"), c ("syncNote", "1/8"),
                                                 v ("threshold", -16), v ("detector", 20), v ("scHpf", 120), v ("makeup", 2.5f) } },
            { "Mix Bus", "Tube Bus Warmth",    { c ("mode", "Vari-Mu"), c ("topology", "Feedback"), c ("ratio", "3:1"), c ("attack", "30"), c ("releaseMode", "Auto"),
                                                 v ("threshold", -18), v ("detector", 60), v ("color", 35), v ("makeup", 2.0f) } },
            { "Mix Bus", "Open Top Polish",    { c ("mode", "Discrete"), c ("ratio", "1.5:1"), c ("attack", "30"), v ("release", 400),
                                                 v ("threshold", -12), v ("detector", 50), v ("scHpf", 80), v ("color", 20), v ("makeup", 1.0f) } },
            { "Mix Bus", "Parallel Mix Bus",   { c ("mode", "VCA"), c ("ratio", "10:1"), c ("attack", "1"), v ("release", 100),
                                                 v ("threshold", -28), v ("detector", 15), v ("color", 20), v ("mix", 25), v ("makeup", 1.5f) } },

            // Mastering: low ratios, slow attack, mostly AVG detection, the low end kept out of the detector.
            { "Mastering", "Mastering Glue",   { c ("mode", "Discrete"), c ("ratio", "1.5:1"), c ("attack", "30"), c ("releaseMode", "Auto"),
                                                 v ("threshold", -10), v ("detector", 70), v ("scHpf", 60), v ("makeup", 0.8f) } },
            { "Mastering", "1 dB Touch",       { c ("mode", "Digital"), c ("ratio", "1.5:1"), c ("attack", "30"), v ("release", 300),
                                                 v ("threshold", -8), v ("detector", 70), v ("scHpf", 60), v ("makeup", 0.5f) } },
            { "Mastering", "Transparent Control", { c ("mode", "Digital"), c ("ratio", "2:1"), c ("attack", "10"), v ("release", 250),
                                                 v ("threshold", -12), v ("detector", 50), v ("scHpf", 40), v ("makeup", 1.0f) } },
            { "Mastering", "Tube Mastering",   { c ("mode", "Vari-Mu"), c ("topology", "Feedback"), c ("ratio", "1.5:1"), c ("attack", "30"), c ("releaseMode", "Auto"),
                                                 v ("threshold", -12), v ("detector", 80), v ("scHpf", 60), v ("color", 15), c ("oversample", "4x"), v ("makeup", 1.0f) } },
            { "Mastering", "Thick Master",     { c ("mode", "Diode"), c ("ratio", "2:1"), c ("attack", "30"), c ("releaseMode", "Auto"),
                                                 v ("threshold", -12), v ("detector", 60), v ("color", 20), c ("oversample", "4x"), v ("makeup", 1.2f) } },
            { "Mastering", "Loud Modern Master", { c ("mode", "VCA"), c ("ratio", "2:1"), c ("attack", "10"), c ("releaseMode", "Auto"),
                                                 v ("threshold", -14), v ("detector", 40), v ("scHpf", 90), v ("color", 15), c ("oversample", "4x"), v ("makeup", 2.0f) } },
            { "Mastering", "Slow Leveler",     { c ("mode", "Discrete"), c ("ratio", "1.5:1"), c ("attack", "30"), v ("release", 1200),
                                                 v ("threshold", -16), v ("detector", 100), v ("scHpf", 50), v ("makeup", 1.5f) } },
            { "Mastering", "Parallel Master",  { c ("mode", "Digital"), c ("ratio", "3:1"), c ("attack", "1"), v ("release", 150),
                                                 v ("threshold", -20), v ("detector", 30), v ("scHpf", 60), v ("mix", 25), v ("makeup", 1.0f) } },
            { "Mastering", "Dynamic Classical", { c ("mode", "Digital"), c ("ratio", "1.5:1"), c ("attack", "30"), v ("release", 800),
                                                 v ("threshold", -6), v ("detector", 90), v ("scHpf", 40) } },
            { "Mastering", "Analog Warmth Master", { c ("mode", "Diode"), c ("ratio", "1.5:1"), c ("attack", "30"), c ("releaseMode", "Auto"),
                                                 v ("threshold", -10), v ("detector", 70), v ("scHpf", 60), v ("color", 25), c ("oversample", "4x"), v ("makeup", 0.8f) } },

            // Genre starting points for the mix bus.
            { "Genre Bus", "Rock Bus",         { c ("mode", "VCA"), c ("ratio", "4:1"), c ("attack", "10"), v ("release", 100),
                                                 v ("threshold", -16), v ("detector", 25), v ("scHpf", 80), v ("color", 15), v ("makeup", 2.5f) } },
            { "Genre Bus", "Pop Sheen",        { c ("mode", "Discrete"), c ("ratio", "2:1"), c ("attack", "10"), c ("releaseMode", "Auto"),
                                                 v ("threshold", -14), v ("detector", 40), v ("scHpf", 90), v ("color", 10), v ("makeup", 1.8f) } },
            { "Genre Bus", "Hip-Hop Low End",  { c ("mode", "VCA"), c ("ratio", "3:1"), c ("attack", "30"), v ("release", 200),
                                                 v ("threshold", -14), v ("detector", 40), v ("scHpf", 140), v ("makeup", 2.0f) } },
            { "Genre Bus", "EDM Pump",         { c ("mode", "VCA"), c ("ratio", "4:1"), c ("attack", "3"), c ("releaseMode", "Sync"), c ("syncNote", "1/4"),
                                                 v ("threshold", -20), v ("detector", 10), v ("makeup", 3.0f) } },
            { "Genre Bus", "Acoustic & Jazz",  { c ("mode", "Vari-Mu"), c ("ratio", "1.5:1"), c ("attack", "30"), c ("releaseMode", "Auto"),
                                                 v ("threshold", -12), v ("detector", 80), v ("scHpf", 60), v ("makeup", 1.0f) } },
            { "Genre Bus", "Orchestral & Film", { c ("mode", "Digital"), c ("ratio", "1.5:1"), c ("attack", "30"), v ("release", 600),
                                                 v ("threshold", -14), v ("detector", 90), v ("scHpf", 40), v ("makeup", 1.0f) } },
            { "Genre Bus", "Metal Wall",       { c ("mode", "Diode"), c ("ratio", "4:1"), c ("attack", "3"), v ("release", 80),
                                                 v ("threshold", -18), v ("detector", 20), v ("scHpf", 120), v ("color", 25), v ("makeup", 3.0f) } },

            { "Drums", "Drum Bus Smash",       { c ("mode", "Diode"), c ("topology", "Feedback"), c ("ratio", "10:1"), c ("attack", "1"), v ("release", 120),
                                                 v ("threshold", -24), v ("detector", 10), v ("color", 40), v ("mix", 55), v ("makeup", 4.0f) } },
            { "Drums", "Parallel Crush",       { c ("mode", "VCA"), c ("ratio", "20:1"), c ("attack", "0.1"), v ("release", 80),
                                                 v ("threshold", -30), v ("detector", 0), v ("color", 25), v ("mix", 30), v ("makeup", 3.0f) } },
            { "Drums", "Drum Glue",            { c ("mode", "VCA"), c ("ratio", "4:1"), c ("attack", "3"), v ("release", 200),
                                                 v ("threshold", -18), v ("detector", 20), v ("color", 20), v ("makeup", 2.5f) } },
            { "Drums", "Kick & Snare Punch",   { c ("mode", "VCA"), c ("ratio", "4:1"), c ("attack", "30"), v ("release", 100),
                                                 v ("threshold", -20), v ("detector", 0), v ("makeup", 2.5f) } },
            { "Drums", "Room Breathe",         { c ("mode", "VCA"), c ("ratio", "6:1"), c ("attack", "3"), c ("releaseMode", "Sync"), c ("syncNote", "1/4"),
                                                 v ("threshold", -22), v ("detector", 25), v ("scHpf", 150), v ("makeup", 3.0f) } },
            { "Drums", "Snap and Hold",        { c ("mode", "Discrete"), c ("ratio", "4:1"), c ("attack", "30"), v ("release", 150),
                                                 v ("threshold", -20), v ("detector", 15), v ("makeup", 2.5f) } },
            { "Drums", "Lo-Fi Grit",           { c ("mode", "Diode"), c ("ratio", "20:1"), c ("attack", "0.3"), v ("release", 200),
                                                 v ("threshold", -26), v ("detector", 10), v ("color", 70), v ("mix", 60), v ("makeup", 3.0f) } },

            { "Vocals & Keys", "Vocal Bus Level", { c ("mode", "Vari-Mu"), c ("ratio", "3:1"), c ("attack", "10"), v ("release", 300),
                                                 v ("threshold", -20), v ("detector", 70), v ("scHpf", 120), v ("makeup", 2.0f) } },
            { "Vocals & Keys", "Backing Vocal Glue", { c ("mode", "Vari-Mu"), c ("ratio", "2:1"), c ("attack", "10"), c ("releaseMode", "Auto"),
                                                 v ("threshold", -18), v ("detector", 70), v ("scHpf", 150), v ("makeup", 1.5f) } },
            { "Vocals & Keys", "Guitar Bus",   { c ("mode", "VCA"), c ("ratio", "3:1"), c ("attack", "10"), v ("release", 200),
                                                 v ("threshold", -18), v ("detector", 40), v ("scHpf", 100), v ("makeup", 2.0f) } },
            { "Vocals & Keys", "Strings & Pads", { c ("mode", "Vari-Mu"), c ("ratio", "1.5:1"), c ("attack", "30"), v ("release", 800),
                                                 v ("threshold", -16), v ("detector", 90), v ("makeup", 1.0f) } },
            { "Vocals & Keys", "Synth Pump",   { c ("mode", "VCA"), c ("ratio", "10:1"), c ("attack", "0.3"), c ("releaseMode", "Sync"), c ("syncNote", "1/4"),
                                                 v ("threshold", -28), v ("detector", 10), v ("makeup", 3.0f) } },
            { "Vocals & Keys", "Piano Smooth", { c ("mode", "Discrete"), c ("ratio", "2:1"), c ("attack", "30"), c ("releaseMode", "Auto"),
                                                 v ("threshold", -18), v ("detector", 80), v ("makeup", 1.5f) } },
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
