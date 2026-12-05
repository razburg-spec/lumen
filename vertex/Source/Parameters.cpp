#include "Parameters.h"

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

    juce::String dbString (float v, int)
    {
        return (v > 0.0f ? "+" : "") + juce::String (v, 1) + " dB";
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    using namespace ParamID;
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    // Opens transparent: no drive, ceiling at 0 dBTP, so nothing changes unless the track goes over.
    layout.add (std::make_unique<APC> (juce::ParameterID { mode, 1 }, "Mode", Choices::modes(), 0));
    layout.add (std::make_unique<APF> (juce::ParameterID { input, 1 }, "Input", Range (-12.0f, 24.0f, 0.1f), 0.0f,
                                       unit ("dB").withStringFromValueFunction (dbString)));
    layout.add (std::make_unique<APF> (juce::ParameterID { ceiling, 1 }, "Ceiling", Range (-12.0f, 0.0f, 0.1f), 0.0f,
                                       unit ("dB").withStringFromValueFunction (dbString)));
    layout.add (std::make_unique<APB> (juce::ParameterID { truePeak, 1 }, "True Peak", true));
    layout.add (std::make_unique<APF> (juce::ParameterID { release, 1 }, "Release", skewed (1.0f, 1000.0f, 100.0f, 0.1f), 100.0f,
                                       unit ("ms").withStringFromValueFunction ([] (float v, int)
                                       { return v < 10.0f ? juce::String (v, 1) + " ms" : juce::String (juce::roundToInt (v)) + " ms"; })));
    layout.add (std::make_unique<APB> (juce::ParameterID { autoRelease, 1 }, "Auto Release", true));
    layout.add (std::make_unique<APF> (juce::ParameterID { lookahead, 1 }, "Lookahead", Range (0.0f, 5.0f, 0.01f), 1.5f,
                                       unit ("ms").withStringFromValueFunction ([] (float v, int) { return juce::String (v, 2) + " ms"; })));
    layout.add (std::make_unique<APB> (juce::ParameterID { soft, 1 }, "Soft Envelope", true));
    layout.add (std::make_unique<APF> (juce::ParameterID { bassProtect, 1 }, "Bass Protect", Range (0.0f, 100.0f, 0.1f), 0.0f, unit ("%")));
    layout.add (std::make_unique<APF> (juce::ParameterID { bassFreq, 1 }, "Bass Freq", skewed (60.0f, 250.0f, 120.0f, 1.0f), 120.0f,
                                       unit ("Hz").withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " Hz"; })));
    layout.add (std::make_unique<APF> (juce::ParameterID { warmth, 1 }, "Warmth", Range (0.0f, 100.0f, 0.1f), 40.0f, unit ("%")));
    layout.add (std::make_unique<APF> (juce::ParameterID { width, 1 }, "Width", Range (0.0f, 200.0f, 0.1f), 100.0f, unit ("%")));
    layout.add (std::make_unique<APF> (juce::ParameterID { monoBass, 1 }, "Mono Bass", skewed (20.0f, 300.0f, 100.0f, 1.0f), 20.0f,
                                       unit ("Hz").withStringFromValueFunction ([] (float v, int)
                                       { return v <= 21.0f ? juce::String ("Off") : juce::String (juce::roundToInt (v)) + " Hz"; })));
    layout.add (std::make_unique<APC> (juce::ParameterID { oversample, 1 }, "Oversampling", Choices::oversampling(), 2));
    layout.add (std::make_unique<APC> (juce::ParameterID { renderOs, 1 }, "Render Oversampling", Choices::renderOs(), 2));
    layout.add (std::make_unique<APC> (juce::ParameterID { phase, 1 }, "Phase", Choices::phases(), 0));
    layout.add (std::make_unique<APB> (juce::ParameterID { delta, 1 }, "Delta", false));
    layout.add (std::make_unique<APB> (juce::ParameterID { levelMatch, 1 }, "Level Match", false));
    layout.add (std::make_unique<APC> (juce::ParameterID { dither, 1 }, "Dither", Choices::dither(), 0));
    layout.add (std::make_unique<APC> (juce::ParameterID { target, 1 }, "Target", Choices::targetNames(), 0));
    // Immersive. Added in 0.2.0 (sessions from before load with these defaults: fully linked, LFE untouched).
    layout.add (std::make_unique<APF> (juce::ParameterID { zoneLink, 1 }, "Zone Link", Range (0.0f, 100.0f, 0.1f), 100.0f, unit ("%")));
    layout.add (std::make_unique<APB> (juce::ParameterID { processLfe, 1 }, "Process LFE", false));
    return layout;
}
