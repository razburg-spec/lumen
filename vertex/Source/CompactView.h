#pragma once
#include "PluginProcessor.h"
#include "gui/RackWidgets.h"

// Collapsed view for the Pro Partner Rack: one rack strip with the main controls and meters.
// The rack draws its own buttons (open, order, bypass) in controlsArea().
class VertexCompact : public juce::Component
{
public:
    static constexpr int designWidth = 1260, designHeight = 128;

    explicit VertexCompact (VertexProcessor&);

    void paint (juce::Graphics&) override;
    void resized() override;
    void poll();

    juce::Rectangle<int> controlsArea() const { return controls; }
    juce::String layoutJson() const;

private:
    VertexProcessor& processor;
    ChromeKnob mode, input, ceiling, release, lookahead, bassProtect, width, zoneLink;   // Zone Link replaces Width on speaker layouts
    NeedleMeter grMeter { NeedleMeter::Scale::gainReduction, "GR" };
    LedLadder inMeter { "In" }, outMeter { "Out" };
    juce::Rectangle<int> rack, nameSection, knobSection, meterSection, controls;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VertexCompact)
};
