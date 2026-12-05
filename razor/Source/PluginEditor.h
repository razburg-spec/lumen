#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "gui/RbaLookAndFeel.h"
#include "gui/RackWidgets.h"
#include "gui/Toolbar.h"
#include "gui/ClipScreen.h"
#include <rba/UpdateBanner.h>
#include <rba/ActivationPanel.h>
#include <rba/ChannelMeters.h>

// The whole interface, laid out at a fixed design size and scaled as a unit.
// Styled as one rack unit (the Pro Partner Pack look), so it sits in the Pro Partner Rack unchanged.
class RazorView : public juce::Component,
                  private juce::ChangeListener
{
public:
    static constexpr int designWidth = 1260, designHeight = 640;

    explicit RazorView (RazorProcessor&);
    ~RazorView() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void poll();
    // Layout of the rack unit as JSON (used to build the 3D panel renders).
    juce::String layoutJson() const;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void showManual (bool show);
    void showActivation (bool show);
    void updateHistoryButtons();
    void updateSections();
    void updateImmersive();

    RazorProcessor& processor;

    // Top row
    ChromeKnob shape, warmth;
    NeedleMeter clipMeter { NeedleMeter::Scale::gainReduction, "CLIP DEPTH" };
    LedLadder inMeter { "In" }, outMeter { "Out" };
    ClipScreen screen;

    // Bottom row
    ChromeKnob drive, ceiling, mix, transient, body, speed, crossover, lowBand, highBand, oversample, renderOs, stereo;
    LampButton levelMatch { "Level Match" }, lock { "Lock" }, delta { "Delta" }, split { "On" }, bands { "On" };
    APVTS::ButtonAttachment levelMatchAttachment, lockAttachment, deltaAttachment, splitAttachment, bandsAttachment;
    juce::ParameterAttachment splitWatch, bandsWatch, shapeWatch;

    // Immersive (5.0 .. 9.1.6): Zone Link takes the Stereo knob's place, channel bars replace the In / Out ladders.
    ChromeKnob zoneLink;
    LampButton processLfe { "LFE" };
    APVTS::ButtonAttachment processLfeAttachment;
    juce::ParameterAttachment lfeWatch;
    rba::ChannelMeterStrip channelMeters;
    rba::immersive::Layout shownLayout;
    bool immersive = false;
    std::array<float, rba::immersive::numZones> zoneShown {};   // per-zone clip depth with a slow fall

    juce::Rectangle<int> rackArea, modeSection, meterSection, screenSection, clipSection, tbSection, bandSection, outSection;

    // Toolbar
    PresetBar presets;
    ToolButton undoButton { "Undo", ToolButton::Glyph::undo }, redoButton { "Redo", ToolButton::Glyph::redo },
               resetButton { "Reset" }, helpButton { "User guide", ToolButton::Glyph::help };
    std::unique_ptr<ManualPanel> manual;

    rba::Activation& licence;
    rba::ActivationBadge licenceBadge;
    std::unique_ptr<rba::ActivationPanel> activation;

    rba::UpdateBanner update { "Shear", "razor", JucePlugin_VersionString,
                               { Theme::surface, Theme::line, Theme::text, Theme::muted, Theme::amber } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RazorView)
};

class RazorEditor : public juce::AudioProcessorEditor,
                    private juce::Timer
{
public:
    explicit RazorEditor (RazorProcessor&);
    ~RazorEditor() override;

    void resized() override;

private:
    void timerCallback() override { view.poll(); }

    RbaLookAndFeel lookAndFeel;
    juce::TooltipWindow tooltips { this, 600 };
    RazorView view;

    float openScale = 0.0f;   // the scale the window opened at (0 until it has opened: nothing is remembered before)

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RazorEditor)
};
