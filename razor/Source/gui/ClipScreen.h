#pragma once
#include "Widgets.h"
#include "../dsp/RazorEngine.h"

// The Clip Map: a backlit display with the rolling waveform (what went in behind, what comes out in
// front) and every clip marked in colour where it happened (red on attacks, blue on the body), the
// transfer curve of the current Shape and Warmth, and how audible the clipping is.
class ClipScreen : public juce::Component
{
public:
    ClipScreen (RazorEngine&, APVTS&);

    void paint (juce::Graphics&) override;
    void refresh();
    // Immersive: give the curve's corner (widened to sideWidth) to the per-channel bars laid over it.
    void setSideWidth (float w) { sideWidth = w; repaint(); }
    juce::Rectangle<int> sideArea() const;

private:
    void paintMap (juce::Graphics&, juce::Rectangle<float>);
    void paintCurve (juce::Graphics&, juce::Rectangle<float>);
    void paintReadouts (juce::Graphics&, juce::Rectangle<float>);

    RazorEngine& engine;
    APVTS& state;
    float clipHold = 0.0f;
    int clipHoldFrames = 0;
    float audShown = -120.0f;
    float sideWidth = 0.0f;
};
