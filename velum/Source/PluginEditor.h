#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "gui/RbaLookAndFeel.h"
#include "gui/Toolbar.h"
#include "gui/VelumScreen.h"
#include <obsidian/Obsidian.h>
#include <rba/UpdateBanner.h>
#include <rba/ActivationPanel.h>

// The whole interface at a fixed design size, scaled as a unit. One black glass rack unit of the
// Surgical Partner Pack: rack ears with screws and metal handles, the hi-res screen on the left,
// Amount on the right, the band controls of the current mode under the screen, dynamics below.
class VelumView : public juce::Component,
                  private juce::ChangeListener
{
public:
    static constexpr int designWidth = 1280, designHeight = 860;

    explicit VelumView (VelumProcessor&);
    ~VelumView() override;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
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
    void updateModeControls();
    void learnClicked();
    void showLearnMenu();
    void copyMapTo (int targetMode);   // 0 Single, 1 Dual
    void paintFallbackPanel (juce::Graphics&);
    void layoutBandKeys();
    VelumEngine::LearnMap senseMap() const;                  // learned map, or the general one until Learn
    juce::Rectangle<float> senseCell (int index, int count) const;
    int mode() const;

    VelumProcessor& processor;

    VelumScreen screen;
    Obsidian::Segments modeSelect, phaseSelect;
    Pill learn { "Learn" }, listen { "Delta" }, midSide { "Mid / Side" }, wide { "Wide" }, toDual { "Copy to Dual" };
    juce::AudioProcessorValueTreeState::ButtonAttachment listenAttachment, wideAttachment;
    juce::ParameterAttachment stereoAttachment, modeWatch;

    Knob amount;
    Knob singleFreq, singleWidth, singleRange;
    Knob shFreq, shWidth, shRange, sFreq, sWidth, sRange;
    Knob senseRange;
    // Per band Solo / Bypass keys (slot 1..6; which ones show depends on the mode).
    std::array<std::unique_ptr<Pill>, VelumEngine::maxBands> soloKeys, bypassKeys;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> bandKeyAttachments;
    int shownSenseBands = -1;
    std::array<float, VelumEngine::maxBands> shownShift {};
    Knob speed, character, follow, lookahead, mix, output;

    juce::Rectangle<int> plateArea, headerArea, badgeArea, screenPocket, bandPocket, sidePocket, mainPocket;
    int shownLearnState = -1;
    bool learnPopup = false;

    // Toolbar
    PresetBar presets;
    ToolButton undoButton { "Undo", ToolButton::Glyph::undo }, redoButton { "Redo", ToolButton::Glyph::redo },
               resetButton { "Reset" }, helpButton { "User guide", ToolButton::Glyph::help };
    std::unique_ptr<ManualPanel> manual;

    rba::Activation& licence;
    rba::ActivationBadge licenceBadge;
    std::unique_ptr<rba::ActivationPanel> activation;

    rba::UpdateBanner update { "Velum", "velum", JucePlugin_VersionString,
                               { Theme::surface, Theme::line, Theme::text, Theme::muted, Theme::accent } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VelumView)
};

class VelumEditor : public juce::AudioProcessorEditor,
                    private juce::Timer
{
public:
    explicit VelumEditor (VelumProcessor&);
    ~VelumEditor() override;

    void resized() override;

private:
    void timerCallback() override { view.poll(); }

    RbaLookAndFeel lookAndFeel;
    juce::TooltipWindow tooltips { this, 600 };
    VelumView view;

    float openScale = 0.0f;   // the scale the window opened at; 0 while constructing (see rba/EditorSize.h)

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VelumEditor)
};
