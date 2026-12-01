#pragma once
#include "Theme.h"
#include "Widgets.h"
#include "../PluginProcessor.h"

// The recessed glass screen: live spectrum before (filled) and after (line), the reduction curve
// glowing from the top, the learned resonances as draggable nodes, the Range handles, and a
// softening-activity strip. Curves are smooth splines through 768 log-spaced points, drawn as
// vectors at the window's real resolution, so they never show stair steps.
class MatteScreen : public juce::Component,
                    public juce::SettableTooltipClient
{
public:
    explicit MatteScreen (MatteProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void poll();          // ~60 Hz from the editor
    void refreshNodes();  // after Learn or a session load

    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;   // empty spot: add a resonance by hand
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;   // over a node: width
    void mouseExit (const juce::MouseEvent&) override { hoverNode = -1; hoverHandle = -1; repaint(); }

    // Text in the top-left corner (Learn status), set by the editor.
    juce::String status;

private:
    float xForHz (float hz) const;
    float hzForX (float x) const;
    float yForDb (float db) const;        // spectrum
    float yForCut (float cut) const;      // reduction curve (0 at the top line)
    juce::Path smoothPath (const float* values, bool spectrum) const;
    int nodeAt (juce::Point<float>) const;
    int handleAt (juce::Point<float>) const;
    void showNodeMenu (int node);
    void showScreenMenu();
    void askFrequency (int node);
    void addNodeAt (juce::Point<float>);

    MatteProcessor& processor;
    MatteEngine::Display target, shown;
    bool haveData = false;
    std::vector<rba::resonance::Node> nodes;

    juce::Rectangle<float> plot, strip;
    int hoverNode = -1, dragNode = -1, hoverHandle = -1, dragHandle = -1;
    juce::ParameterAttachment lowAttachment, highAttachment;
    float lowHz = 300.0f, highHz = 16000.0f;
};
