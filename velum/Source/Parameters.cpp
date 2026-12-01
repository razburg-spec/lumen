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
    juce::String dbString (float v, int)  { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB"; }
    juce::String cutString (float v, int) { return juce::String (v, 1) + " dB"; }
    juce::String octString (float v, int) { return juce::String (v, 2) + " oct"; }
    juce::String pctString (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; }

    std::unique_ptr<APF> freq (const char* id, const char* name, float lo, float hi, float def)
    {
        return std::make_unique<APF> (juce::ParameterID { id, 1 }, name, skewed (lo, hi, std::sqrt (lo * hi), 1.0f), def,
                                      unit ("Hz").withStringFromValueFunction (hzString));
    }
    std::unique_ptr<APF> width (const char* id, const char* name, float def)
    {
        return std::make_unique<APF> (juce::ParameterID { id, 1 }, name, Range (0.2f, 2.0f, 0.01f), def,
                                      unit ("oct").withStringFromValueFunction (octString));
    }
    std::unique_ptr<APF> range (const char* id, const char* name, float def)
    {
        return std::make_unique<APF> (juce::ParameterID { id, 1 }, name, Range (0.0f, 24.0f, 0.1f), def,
                                      unit ("dB").withStringFromValueFunction (cutString));
    }
    std::unique_ptr<APF> percent (const char* id, const char* name, float def)
    {
        return std::make_unique<APF> (juce::ParameterID { id, 1 }, name, Range (0.0f, 100.0f, 0.1f), def,
                                      unit ("%").withStringFromValueFunction (pctString));
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    using namespace ParamID;
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    // Opens transparent: Amount 0 %, so nothing is reduced until the user turns it up.
    layout.add (std::make_unique<APC> (juce::ParameterID { mode, 1 }, "Mode", Choices::modes(), 2));
    layout.add (percent (amount, "Amount", 0.0f));
    layout.add (freq (singleFreq, "Single Freq", 2000.0f, 16000.0f, 6500.0f));
    layout.add (width (singleWidth, "Single Width", 0.8f));
    layout.add (range (singleRange, "Single Range", 12.0f));
    layout.add (std::make_unique<APB> (juce::ParameterID { wide, 1 }, "Wide", false));
    layout.add (freq (shFreq, "Sh Freq", 2000.0f, 8000.0f, 4000.0f));
    layout.add (width (shWidth, "Sh Width", 0.9f));
    layout.add (range (shRange, "Sh Range", 10.0f));
    layout.add (freq (sFreq, "S Freq", 4000.0f, 16000.0f, 7500.0f));
    layout.add (width (sWidth, "S Width", 0.7f));
    layout.add (range (sRange, "S Range", 10.0f));
    layout.add (range (senseRange, "Sense Range", 10.0f));
    layout.add (percent (speed, "Speed", 50.0f));
    layout.add (percent (character, "Character", 50.0f));
    layout.add (percent (follow, "Follow", 50.0f));
    layout.add (std::make_unique<APF> (juce::ParameterID { lookahead, 1 }, "Lookahead", Range (0.0f, 10.0f, 0.1f), 3.0f,
                                       unit ("ms").withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " ms"; })));
    layout.add (percent (mix, "Mix", 100.0f));
    layout.add (std::make_unique<APF> (juce::ParameterID { output, 1 }, "Output", Range (-12.0f, 12.0f, 0.1f), 0.0f,
                                       unit ("dB").withStringFromValueFunction (dbString)));
    layout.add (std::make_unique<APB> (juce::ParameterID { listen, 1 }, "Delta", false));
    layout.add (std::make_unique<APC> (juce::ParameterID { stereo, 1 }, "Stereo", Choices::stereo(), 0));
    layout.add (std::make_unique<APC> (juce::ParameterID { phase, 1 }, "Phase", Choices::phases(), 1));
    for (int b = 0; b < 6; ++b)
    {
        layout.add (std::make_unique<APB> (juce::ParameterID { solo (b), 1 }, "Band " + juce::String (b + 1) + " Solo", false));
        layout.add (std::make_unique<APB> (juce::ParameterID { bypass (b), 1 }, "Band " + juce::String (b + 1) + " Bypass", false));
        layout.add (std::make_unique<APF> (juce::ParameterID { senseShift (b), 1 }, "Sense Band " + juce::String (b + 1) + " Shift",
                                           Range (-12.0f, 12.0f, 0.01f), 0.0f,
                                           juce::AudioParameterFloatAttributes().withLabel ("st").withStringFromValueFunction (
                                               [] (float v, int) { return (v > 0.005f ? "+" : "") + juce::String (v, 2) + " st"; })));
    }
    return layout;
}
