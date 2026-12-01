#pragma once
#include <obsidian/Obsidian.h>
#include <obsidian/Analyzer.h>
#include "../dsp/VelumEngine.h"

// The black glass screen: live pre/post spectrum (high resolution, smooth curves), the de-esser's
// reduction curve with a node per band, the Learn status and a strip of recent sibilance events.
// In Single and Dual the nodes can be dragged (frequency left/right, depth up/down, wheel = width).
class VelumScreen : public juce::Component,
                    public juce::SettableTooltipClient
{
public:
    VelumScreen (VelumEngine&, juce::AudioProcessorValueTreeState&, std::function<double()> sampleRate);

    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    static constexpr float fLow = 800.0f, fHigh = 20000.0f;

private:
    struct Node { juce::Point<float> pos; float freq, cut, oct; juce::String name; int band = 0; bool solo = false, off = false; };

    juce::Rectangle<float> graphArea() const;
    juce::Rectangle<float> eventArea() const;
    float xFor (float hz) const;
    float hzFor (float x) const;
    float yForDb (float db) const;           // spectrum level
    float yForCut (float cutDb) const;       // reduction curve
    float cutForY (float y) const;
    int mode() const;
    std::vector<Node> nodes() const;
    int nodeAt (juce::Point<float>) const;
    int anyNodeAt (juce::Point<float>) const;   // also in Sense (for the Solo / Bypass menu)
    void toggleBandParam (const juce::String& id);
    juce::StringArray paramsForNode (int index) const;   // freq, width, range IDs

    VelumEngine& engine;
    juce::AudioProcessorValueTreeState& state;
    std::function<double()> sampleRate;
    Obsidian::Analyzer pre, post;
    std::array<float, VelumEngine::maxBands> shownCut {};
    int hover = -1, dragging = -1;
};
