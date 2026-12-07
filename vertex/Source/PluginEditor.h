#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "gui/RbaLookAndFeel.h"
#include "gui/RackWidgets.h"
#include "gui/Toolbar.h"
#include "gui/LoudnessScreen.h"
#include <rba/UpdateBanner.h>
#include <rba/ActivationPanel.h>
#include <rba/ChannelMeters.h>

// The whole interface, laid out at a fixed design size and scaled as a unit.
// Styled as one rack unit (the Pro Partner Pack look), so it can later sit in the Pro Partner Rack.
class VertexView : public juce::Component,
                    private juce::ChangeListener
{
public:
    static constexpr int designWidth = 1260, designHeight = 640;

    explicit VertexView (VertexProcessor&);
    ~VertexView() override;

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
    void updatePhaseLamp();
    void updateModeControls();
    void applyAssistant();
    void updateImmersive();   // shows the Immersive controls instead of Stereo on multichannel buses

    VertexProcessor& processor;

    // Top row
    BatSwitch modeSwitch { "Ember", "Glass", "Mode" };
    ChromeKnob warmth;
    NeedleMeter grMeter { NeedleMeter::Scale::gainReduction, "GAIN REDUCTION" };
    LedLadder inMeter { "In" }, outMeter { "Out" };
    LoudnessScreen screen;
    APVTS::ButtonAttachment modeAttachment;

    // Bottom row
    ChromeKnob input, ceiling, release, lookahead, bassProtect, bassFreq, width, monoBass, oversample, renderOs, dither;
    LampButton assist { "Assist" }, truePeak { "True Peak" }, autoRelease { "Auto" }, soft { "Soft" },
               linearPhase { "Linear Phase" }, delta { "Delta" }, levelMatch { "Level Match" };
    APVTS::ButtonAttachment truePeakAttachment, autoReleaseAttachment, softAttachment, deltaAttachment, levelMatchAttachment;
    juce::ParameterAttachment phaseAttachment, modeWatch;

    // Immersive (multichannel buses): Zone Link + Process LFE + a level bar per channel, in place of Stereo.
    ChromeKnob zoneLink;
    LampButton processLfe { "Process LFE" };
    APVTS::ButtonAttachment processLfeAttachment;
    juce::ParameterAttachment lfeWatch;
    rba::ChannelMeterStrip channelMeters;
    rba::immersive::Layout shownLayout;
    bool immersive = false;

    juce::Rectangle<int> rackArea, modeSection, meterSection, screenSection, limitSection, bassSection, stereoSection, outSection;

    // Toolbar
    PresetBar presets;
    ToolButton undoButton { "Undo", ToolButton::Glyph::undo }, redoButton { "Redo", ToolButton::Glyph::redo },
               resetButton { "Reset" }, helpButton { "User guide", ToolButton::Glyph::help };
    std::unique_ptr<ManualPanel> manual;

    rba::Activation& licence;
    rba::ActivationBadge licenceBadge;
    std::unique_ptr<rba::ActivationPanel> activation;

    rba::UpdateBanner update { "Vertex", "vertex", JucePlugin_VersionString,
                               { Theme::surface, Theme::line, Theme::text, Theme::muted, Theme::amber } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VertexView)
};

class VertexEditor : public juce::AudioProcessorEditor,
                      private juce::Timer
{
public:
    explicit VertexEditor (VertexProcessor&);
    ~VertexEditor() override;

    void resized() override;

private:
    void timerCallback() override { view.poll(); }

    RbaLookAndFeel lookAndFeel;
    juce::TooltipWindow tooltips { this, 600 };
    VertexView view;

    float openScale = 0.0f;   // the scale the window opened at (0 until it has opened: nothing is remembered before)

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VertexEditor)
};
