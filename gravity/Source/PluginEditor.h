#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "gui/RbaLookAndFeel.h"
#include "gui/RackWidgets.h"
#include "gui/Toolbar.h"
#include <rba/UpdateBanner.h>
#include <rba/ActivationPanel.h>
#include <rba/ChannelMeters.h>

// The whole interface, laid out at a fixed design size and scaled as a unit.
// Styled as one rack unit (the Pro Partner Pack look), so it can later sit in the Pro Partner Rack.
class GravityView : public juce::Component,
                    private juce::ChangeListener
{
public:
    static constexpr int designWidth = 1260, designHeight = 640;

    explicit GravityView (GravityProcessor&);
    ~GravityView() override;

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
    void updateReleaseControls();
    void setReleaseMode (int mode);
    void updateImmersive();
    void updateLinkButton();

    GravityProcessor& processor;

    // Top row
    ChromeKnob mode;
    NeedleMeter grMeter { NeedleMeter::Scale::gainReduction, "GAIN REDUCTION" };
    NeedleMeter glueMeter { NeedleMeter::Scale::balance, "", "SQUASH", "GLUE" };
    LedLadder inMeter { "In" }, outMeter { "Out" };
    BatSwitch topology { "Feedback", "Feed-forward", "Topology" };
    LampButton extKey { "Ext Key" };
    APVTS::ButtonAttachment topologyAttachment, extKeyAttachment;

    // Bottom row
    ChromeKnob threshold, ratio, attack, release, detector, scHpf, color, oversample, mix, makeup;
    LampButton autoRelease { "Auto" }, syncRelease { "Sync" }, autoGain { "Auto Gain" };
    APVTS::ButtonAttachment autoGainAttachment;
    juce::ParameterAttachment releaseModeAttachment;
    int releaseModeShown = -1;

    // Link group (stereo too): one button that steps Off, 1, 2, 3, 4.
    LampButton linkButton { "Link" };
    juce::ParameterAttachment linkWatch;

    // Immersive (5.0 .. 9.1.6): Zone Link and Process LFE beside Topology, channel bars in the Glue Meter window.
    ChromeKnob zoneLink;
    LampButton processLfe { "LFE" };
    APVTS::ButtonAttachment processLfeAttachment;
    juce::ParameterAttachment lfeWatch;
    rba::ChannelMeterStrip channelMeters;
    rba::immersive::Layout shownLayout;
    bool immersive = false;
    std::array<float, rba::immersive::numZones> zoneShown {};

    juce::Rectangle<int> rackArea, modeSection, meterSection, glueSection, compSection, detSection, colourSection, outSection;

    // Toolbar
    PresetBar presets;
    ToolButton undoButton { "Undo", ToolButton::Glyph::undo }, redoButton { "Redo", ToolButton::Glyph::redo },
               resetButton { "Reset" }, helpButton { "User guide", ToolButton::Glyph::help };
    std::unique_ptr<ManualPanel> manual;

    rba::Activation& licence;
    rba::ActivationBadge licenceBadge;
    std::unique_ptr<rba::ActivationPanel> activation;

    rba::UpdateBanner update { "Gravity", "gravity", JucePlugin_VersionString,
                               { Theme::surface, Theme::line, Theme::text, Theme::muted, Theme::amber } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GravityView)
};

class GravityEditor : public juce::AudioProcessorEditor,
                      private juce::Timer
{
public:
    explicit GravityEditor (GravityProcessor&);
    ~GravityEditor() override;

    void resized() override;

private:
    void timerCallback() override { view.poll(); }

    RbaLookAndFeel lookAndFeel;
    juce::TooltipWindow tooltips { this, 600 };
    GravityView view;

    float openScale = 0.0f;   // the scale the window opened at (0 until it has opened: nothing is remembered before)

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GravityEditor)
};
