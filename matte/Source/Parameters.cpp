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

    juce::String hzString (float v, int)
    {
        return v >= 1000.0f ? juce::String (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
    }

    juce::String percent (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; }
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    using namespace ParamID;
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<APF> (juce::ParameterID { depth, 1 }, "Depth", Range (0.0f, 12.0f, 0.1f), 6.0f,
                                       unit ("dB").withStringFromValueFunction ([] (float v, int) { return "-" + juce::String (v, 1) + " dB max"; })));
    layout.add (std::make_unique<APF> (juce::ParameterID { focus, 1 }, "Focus", Range (0.0f, 100.0f, 0.1f), 35.0f,
                                       unit ("%").withStringFromValueFunction ([] (float v, int)
                                       { return juce::String (v < 50.0f ? "Surgical " : "Broad ") + juce::String (juce::roundToInt (v)); })));
    layout.add (std::make_unique<APF> (juce::ParameterID { speed, 1 }, "Speed", Range (0.0f, 100.0f, 0.1f), 50.0f,
                                       unit ("%").withStringFromValueFunction ([] (float v, int)
                                       { return juce::String (v < 50.0f ? "Fast " : "Smooth ") + juce::String (juce::roundToInt (v)); })));
    layout.add (std::make_unique<APF> (juce::ParameterID { rangeLow, 1 }, "Range Low", skewed (20.0f, 20000.0f, 1000.0f, 1.0f), 300.0f,
                                       unit ("Hz").withStringFromValueFunction (hzString)));
    layout.add (std::make_unique<APF> (juce::ParameterID { rangeHigh, 1 }, "Range High", skewed (20.0f, 20000.0f, 1000.0f, 1.0f), 16000.0f,
                                       unit ("Hz").withStringFromValueFunction (hzString)));
    layout.add (std::make_unique<APF> (juce::ParameterID { balance, 1 }, "Balance", Range (0.0f, 100.0f, 0.1f), 50.0f,
                                       unit ("%").withStringFromValueFunction ([] (float v, int)
                                       { return v < 45.0f ? "Moving " + juce::String (juce::roundToInt (100.0f - v))
                                              : v > 55.0f ? "Fixed " + juce::String (juce::roundToInt (v)) : juce::String ("Even"); })));
    layout.add (std::make_unique<APB> (juce::ParameterID { toneProtect, 1 }, "Tone Protect", true));
    layout.add (std::make_unique<APB> (juce::ParameterID { transientProtect, 1 }, "Transient Protect", true));
    layout.add (std::make_unique<APB> (juce::ParameterID { brightnessKeep, 1 }, "Brightness Keep", true));
    layout.add (std::make_unique<APC> (juce::ParameterID { phase, 1 }, "Phase", Choices::phases(), 1));
    layout.add (std::make_unique<APC> (juce::ParameterID { stereo, 1 }, "Stereo", Choices::stereo(), 0));
    layout.add (std::make_unique<APB> (juce::ParameterID { sidechain, 1 }, "External Sidechain", false));
    layout.add (std::make_unique<APB> (juce::ParameterID { delta, 1 }, "Delta", false));
    layout.add (std::make_unique<APF> (juce::ParameterID { mix, 1 }, "Mix", Range (0.0f, 100.0f, 0.1f), 100.0f,
                                       unit ("%").withStringFromValueFunction (percent)));
    layout.add (std::make_unique<APF> (juce::ParameterID { output, 1 }, "Output", Range (-12.0f, 12.0f, 0.1f), 0.0f,
                                       unit ("dB").withStringFromValueFunction ([] (float v, int)
                                       { return (v > 0.0f ? "+" : "") + juce::String (v, 1) + " dB"; })));
    layout.add (std::make_unique<APB> (juce::ParameterID { autoGain, 1 }, "Auto Gain", true));
    layout.add (std::make_unique<APC> (juce::ParameterID { learnLength, 1 }, "Learn Length", Choices::learnLength(), 1));
    return layout;
}
