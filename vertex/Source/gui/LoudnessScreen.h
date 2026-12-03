#pragma once
#include "Widgets.h"
#include "../dsp/VertexEngine.h"

// The digital half of the metering: a backlit display with the rolling waveform (input behind,
// output in front) and the gain reduction hanging from the top, plus the loudness readouts
// (momentary, short-term, integrated, range, true-peak max) against the chosen target.
// Click the target to pick another; click anywhere else to restart the measurement.
class LoudnessScreen : public juce::Component
{
public:
    LoudnessScreen (VertexEngine&, APVTS&);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void refresh() { repaint(); }

    // A line of text shown over the readouts for a few seconds (assistant results).
    void flash (const juce::String& message, double seconds = 6.0);

private:
    juce::Rectangle<float> waveArea() const;
    juce::Rectangle<float> targetArea() const;
    void showTargetMenu();

    VertexEngine& engine;
    APVTS& state;
    juce::String flashText;
    double flashUntil = 0.0;
};
