#include "Parameters.h"
#include "dsp/Modes.h"

namespace
{
    using APF = juce::AudioParameterFloat;
    using APB = juce::AudioParameterBool;
    using APC = juce::AudioParameterChoice;
    using Range = juce::NormalisableRange<float>;

    Range skewed (float lo, float hi, float centre, float step = 0.0f)
    {
        Range r (lo, hi, step);
        r.setSkewForCentre (centre);
        return r;
    }

    juce::AudioParameterFloatAttributes unit (const char* label) { return juce::AudioParameterFloatAttributes().withLabel (label); }
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    using namespace ParamID;
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    // The defaults barely touch the signal: threshold 0 dB, ratio 1.5:1 (Raz 2026-11-30), no Color, Mix 100%, Makeup 0 dB.
    // Saved sessions store every value, so changing a default never changes an old session.
    layout.add (std::make_unique<APC> (juce::ParameterID { mode, 1 }, "Mode", GravityModes::names(), 0));
    layout.add (std::make_unique<APC> (juce::ParameterID { topology, 1 }, "Topology", Choices::topologies(), 0));
    layout.add (std::make_unique<APF> (juce::ParameterID { threshold, 1 }, "Threshold", Range (-40.0f, 0.0f, 0.1f), 0.0f, unit ("dB")));
    layout.add (std::make_unique<APC> (juce::ParameterID { ratio, 1 }, "Ratio", Choices::ratios(), 1));
    layout.add (std::make_unique<APC> (juce::ParameterID { attack, 1 }, "Attack", Choices::attacks(), 4));
    layout.add (std::make_unique<APF> (juce::ParameterID { release, 1 }, "Release", skewed (50.0f, 2000.0f, 300.0f, 1.0f), 300.0f,
                                       unit ("ms").withStringFromValueFunction ([] (float v, int)
                                       { return v >= 1000.0f ? juce::String (v / 1000.0f, 2) + " s" : juce::String (juce::roundToInt (v)) + " ms"; })));
    layout.add (std::make_unique<APC> (juce::ParameterID { releaseMode, 1 }, "Release Mode", Choices::releaseModes(), 0));
    layout.add (std::make_unique<APC> (juce::ParameterID { syncNote, 1 }, "Sync Note", Choices::syncNotes(), 6));
    layout.add (std::make_unique<APF> (juce::ParameterID { detector, 1 }, "Detector", Range (0.0f, 100.0f, 0.1f), 30.0f,
                                       unit ("").withStringFromValueFunction ([] (float v, int)
                                       {
                                           if (v < 1.0f)  return juce::String ("Peak");
                                           if (v > 99.0f) return juce::String ("AVG");
                                           return juce::String (juce::roundToInt (v)) + "% AVG";
                                       })));
    layout.add (std::make_unique<APF> (juce::ParameterID { scHpf, 1 }, "SC HPF", skewed (20.0f, 300.0f, 90.0f, 1.0f), 20.0f,
                                       unit ("Hz").withStringFromValueFunction ([] (float v, int)
                                       { return v <= 21.0f ? juce::String ("Off") : juce::String (juce::roundToInt (v)) + " Hz"; })));
    layout.add (std::make_unique<APB> (juce::ParameterID { extKey, 1 }, "External Key", false));
    layout.add (std::make_unique<APF> (juce::ParameterID { color, 1 }, "Color", Range (0.0f, 100.0f, 0.1f), 0.0f, unit ("%")));
    layout.add (std::make_unique<APC> (juce::ParameterID { oversample, 1 }, "Oversampling", Choices::oversampling(), 1));
    layout.add (std::make_unique<APF> (juce::ParameterID { mix, 1 }, "Mix", Range (0.0f, 100.0f, 0.1f), 100.0f, unit ("%")));
    layout.add (std::make_unique<APF> (juce::ParameterID { makeup, 1 }, "Makeup", Range (-12.0f, 24.0f, 0.1f), 0.0f, unit ("dB")));
    layout.add (std::make_unique<APB> (juce::ParameterID { autoGain, 1 }, "Auto Gain", false));
    // Immersive and Link (appended last; Off / 100% / LFE untouched leave older sessions exactly as they were).
    layout.add (std::make_unique<APF> (juce::ParameterID { zoneLink, 1 }, "Zone Link", Range (0.0f, 100.0f, 0.1f), 100.0f, unit ("%")));
    layout.add (std::make_unique<APB> (juce::ParameterID { processLfe, 1 }, "Process LFE", false));
    layout.add (std::make_unique<APC> (juce::ParameterID { linkGroup, 1 }, "Link Group", Choices::linkGroups(), 0));
    return layout;
}
