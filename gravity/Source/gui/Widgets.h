#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Theme.h"

using APVTS = juce::AudioProcessorValueTreeState;

// The Raz Burg AudioCrafts mark: royal-blue tile with three nested arcs around a dot.
void drawBrandMark (juce::Graphics&, juce::Rectangle<float> area);
