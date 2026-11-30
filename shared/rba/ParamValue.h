#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace rba
{
    // A parameter's value as of right now, in its own units.
    //
    // Use this in the interface instead of getRawParameterValue(). JUCE tells a parameter's listeners
    // in reverse order, so an editor's watcher runs before the value tree state refreshes its raw
    // value: read there, getRawParameterValue() still holds the previous value (a lamp that shows the
    // last state, a section greyed out the wrong way round). The parameter's own value is already set.
    inline float currentValue (const juce::AudioProcessorValueTreeState& state, const juce::String& id)
    {
        if (auto* p = state.getParameter (id))
            return p->convertFrom0to1 (p->getValue());
        jassertfalse;
        return 0.0f;
    }
}
