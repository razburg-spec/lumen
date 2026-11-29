#pragma once
#include <juce_core/juce_core.h>

// Gravity's five compression modes. Each is an original voicing of a family of circuits:
// how the gain element bends (knee, how the ratio grows with level), how fast it moves, how the
// automatic release behaves, and what the Color stage adds. Every mode uses the same controls.
//
// Internal design notes only (never shown in the plugin, the manual or the website):
//   VCA      - classic console bus compressors and the punchy 2-knee VCA bus units: fast, exact, punchy.
//   Vari-Mu  - variable-mu tube limiters: ratio rises with level, slow and smooth, even harmonics.
//   Diode    - diode-bridge broadcast/mastering compressor-limiters: thick, colour grows with gain reduction.
//   Discrete - high-end discrete class-A mastering compressors (feed-forward, hybrid opto/VCA feel):
//              open top, solid low end, very gentle euphonic colour.
//   Digital  - modern mastering-grade digital compressors and precise plug-in compressors: no colour at all.
namespace GravityModes
{
    enum Mode { vca = 0, variMu, diode, discrete, digital, numModes };

    inline const juce::StringArray& names()
    {
        static const juce::StringArray n { "VCA", "Vari-Mu", "Diode", "Discrete", "Digital" };
        return n;
    }

    // One-line description shown under the mode selector.
    inline juce::String blurb (int mode)
    {
        static const char* text[] = {
            "Fast and exact. Punch and glue for drums and the mix bus.",
            "Tube-style: slow, breathing and warm. The ratio rises as you push it.",
            "Thick and aggressive. Grabs transients; the harder it works, the grittier.",
            "Open and fast. Ignores the deep lows, so the kick never pumps the mix.",
            "Transparent and precise. Hard knee, no colour at all."
        };
        return text[juce::jlimit (0, numModes - 1, mode)];
    }

    struct Voice
    {
        float kneeDb;            // soft-knee width
        float ratioGrowth;       // 0 = fixed ratio; 1 = ratio starts gentle and grows to the set value over ~12 dB
        float attackScale;       // multiplies the Attack setting
        float releaseScale;      // multiplies the Release setting
        float autoFastMs;        // Auto release: fast stage
        float autoSlowMs;        // Auto release: slow stage
        float rmsMs;             // averaging window of the AVG detector
        bool feedbackByDefault;  // the topology the mode is voiced around (only a suggestion for presets)


        // Color stage
        float evenHarmonics;     // asymmetry (2nd harmonic) share
        float oddHarmonics;      // symmetric (3rd harmonic) share
        float driveRange;        // how hard Color = 100% drives the stage
        float grColour;          // extra drive per dB of gain reduction (Diode)
        float lowWeight;         // low-frequency bloom from the "transformer" (dB at 100% Color)
        float topSoftening;      // gentle top roll-off at 100% Color (0..1)

        // Character of the gain element itself (active whenever the mode compresses, Color or not)
        float detectorBias;      // added to the Peak <-> AVG setting (-1..1): how the circuit "hears" level
        float detectorHpfHz;     // built-in detector low cut (0 = none): bass drives the compressor less
        float attackCurve;       // > 0: attack speeds up for big overs (grabs hard transients)
        float autoBlend;         // share of program-dependent release mixed into the manual release
        float grDrive;           // odd (3rd) harmonic added per dB of gain reduction (the gain element distorts as it works)
        float grEven;            // asymmetry (2nd harmonic) added per dB of gain reduction
    };

    inline const Voice& voice (int mode)
    {
        static const Voice v[] = {
            //  knee  growth atk  rel   aFast aSlow   rms   fb     even  odd   drive grCol low   top     detB  hpf    aCrv  aBl   grDrv  grEv
            {   1.0f, 0.0f, 1.0f, 1.0f,  60.f,  900.f, 25.f, false, 0.20f, 0.80f, 2.0f, 0.00f, 0.5f, 0.10f,  -0.20f, 0.0f,  0.0f, 0.00f, 0.0016f, 0.0000f },  // VCA
            {  10.0f, 1.0f, 3.5f, 2.8f, 220.f, 2600.f, 80.f, true,  0.85f, 0.15f, 1.6f, 0.00f, 1.5f, 0.25f,   0.55f, 0.0f,  0.0f, 0.65f, 0.0020f, 0.0060f },  // Vari-Mu
            {   6.0f, 0.5f, 2.0f, 1.5f, 100.f, 1600.f, 40.f, true,  0.45f, 0.55f, 1.8f, 0.06f, 1.2f, 0.20f,   0.10f, 0.0f,  2.5f, 0.35f, 0.0120f, 0.0030f },  // Diode
            {   4.0f, 0.2f, 0.6f, 0.6f,  60.f,  700.f, 30.f, false, 0.70f, 0.30f, 1.0f, 0.00f, 0.8f, 0.00f,   0.00f, 80.f,  0.0f, 0.15f, 0.0008f, 0.0016f },  // Discrete
            {   0.0f, 0.0f, 0.4f, 1.0f,  50.f,  800.f, 20.f, false, 0.00f, 1.00f, 1.6f, 0.00f, 0.0f, 0.00f,  -0.40f, 0.0f,  0.0f, 0.00f, 0.0000f, 0.0000f },  // Digital
        };
        return v[juce::jlimit (0, numModes - 1, mode)];
    }
}
