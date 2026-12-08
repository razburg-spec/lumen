#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "gui/RbaLookAndFeel.h"
#include "gui/KeelScreen.h"
#include "gui/Toolbar.h"
#include <obsidian/Obsidian.h>
#include <rba/UpdateBanner.h>
#include <rba/ActivationPanel.h>

// The whole interface at a fixed design size, scaled as a unit. One black glass rack unit of the
// Surgical Partner Pack (shared/obsidian, same frame as Velum and Matte), with Keel's amber glow.
// The same window on the kick and on the bass: Role and Pair at the top, the relationship screen,
// Balance and the sum read-out on the right, the sub controls under the screen, Carve and Punch below.
class KeelView : public juce::Component,
                 private juce::ChangeListener
{
public:
    static constexpr int designWidth = 1280, designHeight = 860;

    explicit KeelView (KeelProcessor&);
    ~KeelView() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void poll();
    juce::String layoutJson() const;

private:
    using Knob = Obsidian::Knob;
    using Pill = Obsidian::Pill;

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void showManual (bool show);
    void showActivation (bool show);
    void updateHistoryButtons();
    void paintFallbackPanel (juce::Graphics&);
    void paintReadout (juce::Graphics&);

    KeelProcessor& processor;

    KeelScreen screen;
    Obsidian::Segments roleSelect, pairSelect, ownerSelect;
    Pill invert { juce::String::fromUTF8 ("Bass \xc3\x98") }, delta { "Delta" };
    juce::AudioProcessorValueTreeState::ButtonAttachment invertAttachment, deltaAttachment;

    Knob balance;
    Knob crossover, subDepth, monoBelow;
    Knob carve, punch, kickLevel, bassLevel;

    juce::Rectangle<int> plateArea, headerArea, badgeArea, screenPocket, bandPocket, sidePocket, mainPocket, readoutArea;
    juce::String linkText;
    bool linkedNow = false;

    // Toolbar
    PresetBar presets;
    ToolButton undoButton { "Undo", ToolButton::Glyph::undo }, redoButton { "Redo", ToolButton::Glyph::redo },
               resetButton { "Reset" }, helpButton { "User guide", ToolButton::Glyph::help };
    std::unique_ptr<ManualPanel> manual;

    rba::Activation& licence;
    rba::ActivationBadge licenceBadge;
    std::unique_ptr<rba::ActivationPanel> activation;

    rba::UpdateBanner update { "Keel", "keel", JucePlugin_VersionString,
                               { Theme::surface, Theme::line, Theme::text, Theme::muted, Theme::accent } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KeelView)
};

class KeelEditor : public juce::AudioProcessorEditor,
                   private juce::Timer
{
public:
    explicit KeelEditor (KeelProcessor&);
    ~KeelEditor() override;

    void resized() override;

private:
    void timerCallback() override { view.poll(); }

    RbaLookAndFeel lookAndFeel;
    juce::TooltipWindow tooltips { this, 600 };
    KeelView view;

    // Saved-size key. Keel 0.1.0 stored the 0.5x minimum under "Keel" while its window was being built,
    // so it always reopened at 640x430; a new key leaves that bogus value behind.
    static constexpr const char* sizeKey = "KeelWindow";
    float openScale = 0.0f;   // the scale the window opened at (0 until it has opened: nothing is remembered before)

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KeelEditor)
};
