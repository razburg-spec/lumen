#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "gui/RbaLookAndFeel.h"
#include "gui/ObsidianWidgets.h"
#include "gui/MatteScreen.h"
#include "gui/Toolbar.h"
#include <rba/UpdateBanner.h>
#include <rba/ActivationPanel.h>

// The whole interface, laid out at a fixed design size and scaled as a unit.
// Surgical Partner Pack, Obsidian look: glossy black glass body between two rack ears with
// screws and metal handles.
class MatteView : public juce::Component,
                  private juce::ChangeListener
{
public:
    static constexpr int designWidth = 1560, designHeight = 960;

    explicit MatteView (MatteProcessor&);
    ~MatteView() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void poll();

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void showManual (bool show);
    void showActivation (bool show);
    void updateHistoryButtons();
    void updateLearn();
    void updateToggles();
    void showLearnMenu();
    void showProtectMenu();

    MatteProcessor& processor;

    SegmentedChoice phase;
    GlowButton learn { "Learn" }, learnLength { "20 s" };
    MatteScreen screen;
    ObsidianKnob depth, focus, speed, balance, mix, output;
    GlowButton autoGain { "Auto Gain" }, delta { "Delta" }, stereo { "Link" }, protect { "Protect" }, sidechain { "Sidechain" };
    APVTS::ButtonAttachment autoGainAttachment, deltaAttachment, sidechainAttachment;
    juce::ParameterAttachment stereoWatch, learnLengthWatch, protectWatch1, protectWatch2, protectWatch3;

    juce::Rectangle<float> body, leftEar, rightEar, logoArea;

    PresetBar presets;
    ToolButton undoButton { "Undo", ToolButton::Glyph::undo }, redoButton { "Redo", ToolButton::Glyph::redo },
               resetButton { "Reset" }, helpButton { "User guide", ToolButton::Glyph::help };
    std::unique_ptr<ManualPanel> manual;

    rba::Activation& licence;
    rba::ActivationBadge licenceBadge;
    std::unique_ptr<rba::ActivationPanel> activation;

    rba::UpdateBanner update { "Matte", "matte", JucePlugin_VersionString,
                               { Theme::surface, Theme::line, Theme::text, Theme::muted, Theme::rose } };

    bool wasLearning = false;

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
    MatteProcessor& proc;

    float openScale = 1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MatteEditor)
};
