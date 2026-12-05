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

    juce::String dbString (float v, int) { return (v > 0.0f ? "+" : "") + juce::String (v, 1) + " dB"; }
    juce::String depthString (float v, int) { return v <= 0.05f ? juce::String ("0 dB") : "-" + juce::String (v, 1) + " dB"; }
    juce::String percent (float v, int) { return juce::String (juce::roundToInt (v)) + "%"; }
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    using namespace ParamID;
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    // Opens transparent: no drive and the ceiling at 0 dBFS, so only material above the knee is touched.
    layout.add (std::make_unique<APF> (juce::ParameterID { drive, 1 }, "Drive", Range (-12.0f, 24.0f, 0.1f), 0.0f,
                                       unit ("dB").withStringFromValueFunction (dbString)));
    layout.add (std::make_unique<APF> (juce::ParameterID { ceiling, 1 }, "Ceiling", Range (-12.0f, 0.0f, 0.1f), 0.0f,
                                       unit ("dB").withStringFromValueFunction (dbString)));
    layout.add (std::make_unique<APF> (juce::ParameterID { shape, 1 }, "Shape", Range (0.0f, 100.0f, 0.1f), 20.0f,
                                       unit ("%").withStringFromValueFunction ([] (float v, int)
                                       { return juce::String (juce::roundToInt (v)) + "% " + shapeName (v); })));
    layout.add (std::make_unique<APF> (juce::ParameterID { warmth, 1 }, "Warmth", Range (0.0f, 100.0f, 0.1f), 0.0f,
                                       unit ("%").withStringFromValueFunction (percent)));
    layout.add (std::make_unique<APB> (juce::ParameterID { split, 1 }, "Transient Body", false));
    layout.add (std::make_unique<APF> (juce::ParameterID { transient, 1 }, "Transient", Range (0.0f, 12.0f, 0.1f), 0.0f,
                                       unit ("dB").withStringFromValueFunction (depthString)));
    layout.add (std::make_unique<APF> (juce::ParameterID { body, 1 }, "Body", Range (0.0f, 12.0f, 0.1f), 0.0f,
                                       unit ("dB").withStringFromValueFunction (depthString)));
    layout.add (std::make_unique<APF> (juce::ParameterID { speed, 1 }, "Speed", skewed (3.0f, 80.0f, 15.0f, 0.1f), 15.0f,
                                       unit ("ms").withStringFromValueFunction ([] (float v, int) { return juce::String (v, v < 10.0f ? 1 : 0) + " ms"; })));
    layout.add (std::make_unique<APB> (juce::ParameterID { bands, 1 }, "Split Bands", false));
    layout.add (std::make_unique<APF> (juce::ParameterID { crossover, 1 }, "Crossover", skewed (40.0f, 500.0f, 140.0f, 1.0f), 120.0f,
                                       unit ("Hz").withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " Hz"; })));
    layout.add (std::make_unique<APF> (juce::ParameterID { lowBand, 1 }, "Low Band", Range (-12.0f, 12.0f, 0.1f), 0.0f,
                                       unit ("dB").withStringFromValueFunction (dbString)));
    layout.add (std::make_unique<APF> (juce::ParameterID { highBand, 1 }, "High Band", Range (-12.0f, 12.0f, 0.1f), 0.0f,
                                       unit ("dB").withStringFromValueFunction (dbString)));
    layout.add (std::make_unique<APC> (juce::ParameterID { stereo, 1 }, "Stereo", Choices::stereo(), 0));
    layout.add (std::make_unique<APF> (juce::ParameterID { mix, 1 }, "Mix", Range (0.0f, 100.0f, 0.1f), 100.0f,
                                       unit ("%").withStringFromValueFunction (percent)));
    layout.add (std::make_unique<APC> (juce::ParameterID { oversample, 1 }, "Oversampling", Choices::oversampling(), 2));
    layout.add (std::make_unique<APC> (juce::ParameterID { renderOs, 1 }, "Render Oversampling", Choices::renderOs(), 2));
    layout.add (std::make_unique<APB> (juce::ParameterID { lock, 1 }, "Ceiling Lock", true));
    layout.add (std::make_unique<APB> (juce::ParameterID { delta, 1 }, "Delta", false));
    layout.add (std::make_unique<APB> (juce::ParameterID { levelMatch, 1 }, "Level Match", false));
    // Immersive (speaker layouts 5.0 .. 9.1.6). Appended last; stereo and mono ignore them.
    layout.add (std::make_unique<APF> (juce::ParameterID { zoneLink, 1 }, "Zone Link", Range (0.0f, 100.0f, 0.1f), 100.0f,
                                       unit ("%").withStringFromValueFunction (percent)));
    layout.add (std::make_unique<APB> (juce::ParameterID { processLfe, 1 }, "Process LFE", false));
    return layout;
}
