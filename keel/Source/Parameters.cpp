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

    juce::String dbString (float v, int) { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB"; }
    juce::String percent (float v, int)  { return juce::String (juce::roundToInt (v)) + " %"; }
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    using namespace ParamID;
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<APC> (juce::ParameterID { role, 1 }, "Role", Choices::roles(), 0));
    layout.add (std::make_unique<APC> (juce::ParameterID { pair, 1 }, "Pair", Choices::pairs(), 0));
    layout.add (std::make_unique<APB> (juce::ParameterID { delta, 1 }, "Delta", false));

    layout.add (std::make_unique<APF> (juce::ParameterID { balance, 1 }, "Balance", Range (-100.0f, 100.0f, 0.1f), 0.0f,
                                       unit ("").withStringFromValueFunction ([] (float v, int)
                                       {
                                           const int b = juce::roundToInt (v);
                                           return b == 0 ? juce::String ("Even") : (b < 0 ? "Kick " + juce::String (-b) : "Bass " + juce::String (b));
                                       })));
    layout.add (std::make_unique<APF> (juce::ParameterID { kickLevel, 1 }, "Kick Level", Range (-12.0f, 12.0f, 0.1f), 0.0f,
                                       unit ("dB").withStringFromValueFunction (dbString)));
    layout.add (std::make_unique<APF> (juce::ParameterID { bassLevel, 1 }, "Bass Level", Range (-12.0f, 12.0f, 0.1f), 0.0f,
                                       unit ("dB").withStringFromValueFunction (dbString)));
    layout.add (std::make_unique<APC> (juce::ParameterID { subOwner, 1 }, "Sub Owner", Choices::subOwners(), 1));
    layout.add (std::make_unique<APF> (juce::ParameterID { crossover, 1 }, "Crossover", skewed (40.0f, 200.0f, 90.0f, 1.0f), 90.0f,
                                       unit ("Hz").withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " Hz"; })));
    layout.add (std::make_unique<APF> (juce::ParameterID { subDepth, 1 }, "Sub Depth", Range (0.0f, 18.0f, 0.1f), 6.0f,
                                       unit ("dB").withStringFromValueFunction ([] (float v, int) { return "-" + juce::String (v, 1) + " dB"; })));
    layout.add (std::make_unique<APF> (juce::ParameterID { carve, 1 }, "Carve", Range (0.0f, 100.0f, 0.1f), 40.0f,
                                       unit ("%").withStringFromValueFunction (percent)));
    layout.add (std::make_unique<APF> (juce::ParameterID { punch, 1 }, "Punch", Range (0.0f, 100.0f, 0.1f), 50.0f,
                                       unit ("%").withStringFromValueFunction (percent)));
    layout.add (std::make_unique<APB> (juce::ParameterID { bassInvert, 1 }, "Bass Polarity Invert", false));
    layout.add (std::make_unique<APF> (juce::ParameterID { monoBelow, 1 }, "Bass Mono Below", skewed (20.0f, 250.0f, 100.0f, 1.0f), 20.0f,
                                       unit ("Hz").withStringFromValueFunction ([] (float v, int)
                                       { return v <= 20.5f ? juce::String ("Off") : juce::String (juce::roundToInt (v)) + " Hz"; })));
    return layout;
}
