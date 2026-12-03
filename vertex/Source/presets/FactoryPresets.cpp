#include "FactoryPresets.h"

namespace
{
    PresetSetting v (const char* id, float value)        { return { id, value, nullptr }; }
    PresetSetting c (const char* id, const char* label)  { return { id, 0.0f, label }; }

    std::vector<FactoryPreset> build()
    {
        // Every preset starts from the defaults: Glass, Input 0 dB, Ceiling 0 dBTP, True Peak on,
        // Release 100 ms Auto, Lookahead 1.5 ms Soft, 4x (16x offline), linear phase.
        // Choice parameters by label: mode, oversample, renderOs, phase, dither, target.
        return {
            // Classic Styles: the familiar characters of well-known mastering limiters, described by how they behave.
            { "Classic Styles", "Transparent",          { v ("input", 4.0f), v ("ceiling", -1.0f), v ("release", 150), v ("lookahead", 2.0f) } },
            { "Classic Styles", "Allround",             { v ("input", 5.0f), v ("ceiling", -1.0f), v ("release", 100), v ("lookahead", 1.5f), v ("bassProtect", 20) } },
            { "Classic Styles", "Punchy",               { v ("input", 6.0f), v ("ceiling", -1.0f), v ("release", 60), v ("autoRelease", 0), v ("lookahead", 0.6f),
                                                          v ("soft", 0) } },
            { "Classic Styles", "Dynamic",              { v ("input", 4.0f), v ("ceiling", -1.0f), v ("release", 250), v ("lookahead", 3.0f), v ("bassProtect", 25) } },
            { "Classic Styles", "Aggressive",           { v ("input", 9.0f), v ("ceiling", -0.5f), v ("release", 25), v ("autoRelease", 0), v ("lookahead", 0.4f),
                                                          v ("soft", 0) } },
            { "Classic Styles", "Modern Loud",          { v ("input", 9.0f), v ("ceiling", -1.0f), v ("release", 50), v ("lookahead", 1.0f), v ("bassProtect", 45),
                                                          c ("oversample", "8x"), c ("renderOs", "32x") } },
            { "Classic Styles", "Safe",                 { v ("input", 3.0f), v ("ceiling", -1.0f), v ("release", 400), v ("lookahead", 5.0f) } },
            { "Classic Styles", "Bus Limiter",          { v ("input", 4.0f), v ("ceiling", -2.0f), v ("release", 80), v ("lookahead", 1.0f) } },
            { "Classic Styles", "Brickwall Classic",    { v ("input", 6.0f), v ("ceiling", -0.3f), v ("truePeak", 0), v ("release", 30), v ("lookahead", 1.5f),
                                                          v ("soft", 0), c ("oversample", "1x"), c ("renderOs", "Same") } },
            { "Classic Styles", "Smart Release Maximizer", { v ("input", 7.0f), v ("ceiling", -1.0f), v ("release", 120), v ("lookahead", 2.0f), v ("bassProtect", 30) } },
            { "Classic Styles", "Clipper-Style Edge",   { v ("input", 8.0f), v ("ceiling", -0.5f), v ("release", 5), v ("autoRelease", 0), v ("lookahead", 0.0f) } },
            { "Classic Styles", "Valve Limiter",        { c ("mode", "Ember"), v ("warmth", 50), v ("input", 5.0f), v ("ceiling", -1.0f), v ("release", 300),
                                                          v ("autoRelease", 0) } },
            { "Classic Styles", "Optical Leveler",      { c ("mode", "Ember"), v ("warmth", 30), v ("input", 4.0f), v ("ceiling", -1.0f), v ("release", 600),
                                                          v ("lookahead", 5.0f) } },
            { "Classic Styles", "Broadcast Leveler",    { v ("input", 5.0f), v ("ceiling", -2.0f), v ("release", 800), v ("lookahead", 5.0f), v ("bassProtect", 30),
                                                          c ("target", "Broadcast EBU -23") } },
            { "Classic Styles", "Vintage Console Limiter", { c ("mode", "Ember"), v ("warmth", 65), v ("input", 6.0f), v ("ceiling", -0.5f), v ("release", 150),
                                                          v ("lookahead", 0.8f) } },

            // Streaming: loud enough, never squashed, -1 dBTP so the encoders stay clean.
            { "Streaming", "Streaming -14 Clean",   { v ("input", 4.0f), v ("ceiling", -1.0f), c ("target", "Streaming -14") } },
            { "Streaming", "Streaming -14 Warm",    { c ("mode", "Ember"), v ("warmth", 30), v ("input", 4.0f), v ("ceiling", -1.0f), c ("target", "Streaming -14") } },
            { "Streaming", "Open -16",              { v ("input", 2.5f), v ("ceiling", -1.0f), v ("release", 180), c ("target", "Apple Music -16") } },
            { "Streaming", "Dense -11",             { v ("input", 7.0f), v ("ceiling", -1.0f), v ("release", 70), v ("bassProtect", 30), c ("target", "Streaming -14") } },
            { "Streaming", "Podcast -16",           { v ("input", 6.0f), v ("ceiling", -1.0f), v ("release", 150), v ("monoBass", 120), c ("target", "Podcast -16") } },

            // Genre starting points.
            { "Genre", "Pop Polish",                { v ("input", 7.0f), v ("ceiling", -1.0f), v ("release", 80), v ("bassProtect", 25), v ("width", 108) } },
            { "Genre", "EDM Club Loud",             { v ("input", 10.0f), v ("ceiling", -0.3f), v ("release", 40), v ("lookahead", 1.0f), v ("bassProtect", 45),
                                                      v ("monoBass", 110), c ("target", "Club -7") } },
            { "Genre", "Hip-Hop Heavy Low End",     { v ("input", 8.0f), v ("ceiling", -1.0f), v ("release", 90), v ("bassProtect", 60), v ("bassFreq", 110),
                                                      v ("monoBass", 100), c ("target", "Loud Master -9") } },
            { "Genre", "Trap 808 Safe",             { v ("input", 8.5f), v ("ceiling", -1.0f), v ("release", 120), v ("bassProtect", 70), v ("bassFreq", 90),
                                                      v ("monoBass", 120) } },
            { "Genre", "Rock Wall",                 { c ("mode", "Ember"), v ("warmth", 35), v ("input", 8.0f), v ("ceiling", -0.5f), v ("release", 60),
                                                      v ("bassProtect", 20), c ("target", "Loud Master -9") } },
            { "Genre", "Metal Density",             { c ("mode", "Ember"), v ("warmth", 25), v ("input", 10.0f), v ("ceiling", -0.5f), v ("release", 30),
                                                      v ("lookahead", 0.8f), c ("target", "Loud Master -9") } },
            { "Genre", "Techno Drive",              { v ("input", 9.0f), v ("ceiling", -0.5f), v ("release", 50), v ("bassProtect", 50), v ("monoBass", 130) } },
            { "Genre", "House Bounce",              { v ("input", 7.5f), v ("ceiling", -1.0f), v ("release", 140), v ("autoRelease", 0), v ("bassProtect", 35) } },
            { "Genre", "R&B Smooth",                { c ("mode", "Ember"), v ("warmth", 40), v ("input", 6.0f), v ("ceiling", -1.0f), v ("release", 160), v ("bassProtect", 40) } },
            { "Genre", "Acoustic Natural",          { v ("input", 3.0f), v ("ceiling", -1.0f), v ("release", 250), v ("lookahead", 3.0f), c ("target", "Apple Music -16") } },
            { "Genre", "Jazz Open",                 { v ("input", 2.0f), v ("ceiling", -1.0f), v ("release", 300), v ("lookahead", 4.0f), c ("target", "Apple Music -16") } },
            { "Genre", "Orchestral & Film",         { v ("input", 1.5f), v ("ceiling", -1.0f), v ("release", 400), v ("lookahead", 5.0f), c ("target", "Broadcast EBU -23") } },
            { "Genre", "Lo-Fi Warm",                { c ("mode", "Ember"), v ("warmth", 80), v ("input", 5.0f), v ("ceiling", -1.0f), v ("release", 200), v ("width", 85) } },

            // Ember: the valve side.
            { "Ember", "Valve Glow",                { c ("mode", "Ember"), v ("warmth", 45), v ("input", 5.0f), v ("ceiling", -1.0f) } },
            { "Ember", "Gentle Valve Touch",        { c ("mode", "Ember"), v ("warmth", 25), v ("input", 2.0f), v ("ceiling", -1.0f), v ("release", 200) } },
            { "Ember", "Hot Valve Drive",           { c ("mode", "Ember"), v ("warmth", 75), v ("input", 9.0f), v ("ceiling", -0.5f), v ("release", 70) } },
            { "Ember", "Analog Warmth Master",      { c ("mode", "Ember"), v ("warmth", 55), v ("input", 6.0f), v ("ceiling", -1.0f), v ("bassProtect", 30) } },

            // Utility: safety, delivery and special formats.
            { "Utility", "Transparent Peak Catcher", { v ("ceiling", -0.3f), v ("release", 50) } },
            { "Utility", "Safety -1 dBTP",           { v ("ceiling", -1.0f) } },
            { "Utility", "Final Export 16 bit",      { v ("ceiling", -1.0f), c ("dither", "16 bit"), c ("renderOs", "32x") } },
            { "Utility", "Final Export 24 bit",      { v ("ceiling", -1.0f), c ("dither", "24 bit"), c ("renderOs", "32x") } },
            { "Utility", "Broadcast EBU R128",       { v ("ceiling", -1.0f), v ("release", 250), c ("target", "Broadcast EBU -23") } },
            { "Utility", "Broadcast US",             { v ("ceiling", -2.0f), v ("release", 250), c ("target", "Broadcast US -24") } },
            { "Utility", "Vinyl Pre-Master",         { v ("input", 2.0f), v ("ceiling", -3.0f), v ("release", 200), v ("monoBass", 150), v ("width", 92) } },
            { "Utility", "Wide & Safe",              { v ("input", 3.0f), v ("ceiling", -1.0f), v ("width", 125), v ("monoBass", 140) } },
            { "Utility", "Low Latency Tracking",     { v ("ceiling", -1.0f), v ("lookahead", 0.3f), c ("phase", "Minimum"), c ("oversample", "2x") } },
            { "Utility", "Drum Bus Smash",           { v ("input", 9.0f), v ("ceiling", -3.0f), v ("release", 25), v ("autoRelease", 0), v ("lookahead", 0.5f),
                                                       v ("soft", 0) } },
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
