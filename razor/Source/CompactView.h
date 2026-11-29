#pragma once
#include "PluginProcessor.h"
#include "gui/RackWidgets.h"

// Collapsed view for the Pro Partner Rack: one rack strip with the main controls and meters.
// The rack draws its own buttons (open, order, bypass) in controlsArea().
class RazorCompact : public juce::Component
{
public:
    static constexpr int designWidth = 1260, designHeight = 128;

    explicit RazorCompact (RazorProcessor&);

    void paint (juce::Graphics&) override;
    void resized() override;
    void poll();

    juce::Rectangle<int> controlsArea() const { return controls; }
    juce::String layoutJson() const;

private:
    RazorProcessor& processor;
    ChromeKnob drive, ceiling, shape, warmth, transient, body, mix;
    NeedleMeter clipMeter { NeedleMeter::Scale::gainReduction, "CLIP" };
    LedLadder inMeter { "In" }, outMeter { "Out" };
    juce::Rectangle<int> rack, nameSection, knobSection, meterSection, controls;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RazorCompact)
};
