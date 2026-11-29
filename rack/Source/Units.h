#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

// A panel the rack shows for a unit: the full interface or the collapsed strip. It refreshes its
// meters itself while it is on screen.
class UnitPanel : public juce::Component,
                  protected juce::Timer
{
public:
    // Collapsed strips: the area the rack fills with its own buttons, and a click on the strip.
    virtual juce::Rectangle<int> controlsArea() const { return {}; }
    std::function<void()> onBackgroundClick;
    void refreshNow() { timerCallback(); }   // one meter refresh (screenshots, tests)
    void mouseDown (const juce::MouseEvent&) override { if (onBackgroundClick) onBackgroundClick(); }
};

// One plug-in of the pack, compiled into the rack from the plug-in's own sources.
class RackUnit
{
public:
    virtual ~RackUnit() = default;
    virtual juce::String getName() const = 0;
    virtual juce::String getKey() const = 0;          // permanent id in saved sessions
    virtual juce::AudioProcessor& getProcessor() = 0;
    virtual std::unique_ptr<UnitPanel> createFull() = 0;      // 1260 x 640
    virtual std::unique_ptr<UnitPanel> createCompact() = 0;   // 1260 x 128
    virtual float getGainReductionDb() = 0;
};

std::unique_ptr<RackUnit> makeGravityUnit();
std::unique_ptr<RackUnit> makeVertexUnit();
std::unique_ptr<RackUnit> makeRazorUnit();
