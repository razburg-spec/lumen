#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "gui/RbaLookAndFeel.h"
#include "gui/MatteScreen.h"
#include "gui/Toolbar.h"
#include <obsidian/Obsidian.h>
#include <rba/UpdateBanner.h>
#include <rba/ActivationPanel.h>

// The whole interface at a fixed design size, scaled as a unit. One black glass rack unit of the
// Surgical Partner Pack (shared/obsidian, same frame as Velum): rack ears with screws and metal
// handles, the hi-res screen on the left, Depth on the right, detection controls under the screen,
// the shaping knobs below.
class MatteView : public juce::Component,
                  private juce::ChangeListener
{
public:
    static constexpr int designWidth = 1280, designHeight = 860;

    explicit MatteView (MatteProcessor&);
    ~MatteView() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void poll();
    // Layout of the unit as JSON (drives the 3D faceplate render, shared/obsidian/render3d).
    juce::String layoutJson() const;

private:
    using Knob = Obsidian::Knob;
    using Pill = Obsidian::Pill;

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void showManual (bool show);
    void showActivation (bool show);
    void updateHistoryButtons();
    void updateLearn();
    void showLearnMenu();
    void paintFallbackPanel (juce::Graphics&);

    MatteProcessor& processor;

    MatteScreen screen;
    Obsidian::Segments phaseSelect, stereoSelect;
    Pill learn { "Learn" }, learnLength { "20 s" };
    Pill tone { "Tone" }, transient { "Transient" }, air { "Air" }, sidechain { "Sidechain" };
    Pill delta { "Delta" }, autoGain { "Auto Gain" };
    juce::AudioProcessorValueTreeState::ButtonAttachment toneAttachment, transientAttachment, airAttachment,
                                                          sidechainAttachment, deltaAttachment, autoGainAttachment;
    juce::ParameterAttachment learnLengthWatch;

    Knob depth;
    Knob rangeLow, rangeHigh;
    Knob focus, speed, balance, mix, output;

    juce::Rectangle<int> plateArea, headerArea, badgeArea, screenPocket, bandPocket, sidePocket, mainPocket;
    bool wasLearning = false;

    // Toolbar
    PresetBar presets;
    ToolButton undoButton { "Undo", ToolButton::Glyph::undo }, redoButton { "Redo", ToolButton::Glyph::redo },
               resetButton { "Reset" }, helpButton { "User guide", ToolButton::Glyph::help };
    std::unique_ptr<ManualPanel> manual;

    rba::Activation& licence;
    rba::ActivationBadge licenceBadge;
    std::unique_ptr<rba::ActivationPanel> activation;

    rba::UpdateBanner update { "Matte", "matte", JucePlugin_VersionString,
                               { Theme::surface, Theme::line, Theme::text, Theme::muted, Theme::accent } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MatteView)
};

class MatteEditor : public juce::AudioProcessorEditor,
                    private juce::Timer
{
public:
    explicit MatteEditor (MatteProcessor&);
    ~MatteEditor() override;

    void resized() override;

private:
    void timerCallback() override { view.poll(); }

    RbaLookAndFeel lookAndFeel;
    juce::TooltipWindow tooltips { this, 600 };
    MatteView view;

    float openScale = 0.0f;   // the scale the window opened at; 0 while constructing (see rba/EditorSize.h)

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MatteEditor)
};
