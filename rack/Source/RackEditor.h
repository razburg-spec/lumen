#pragma once
#include "RackProcessor.h"
#include <rba/Activation.h>
#include <rba/ActivationPanel.h>
#include <rba/UpdateBanner.h>

// Small rack-panel button: an engraved legend or arrow on a dark recessed key.
class RackKey : public juce::Button
{
public:
    enum class Glyph { text, up, down, power };
    RackKey (const juce::String& label, Glyph g = Glyph::text) : juce::Button (label), glyph (g) {}
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    bool lit = false;   // power key: unit active

private:
    Glyph glyph;
};

// One slot of the rack: a unit shown collapsed (strip) or expanded (header + full interface).
class RackSlot : public juce::Component
{
public:
    static constexpr int headerHeight = 30, stripHeight = 128, fullHeight = 640;

    RackSlot (RackProcessor&, int unitIndex, int position, bool expanded);
    int getDesignHeight() const { return expanded ? headerHeight + fullHeight : stripHeight; }
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();   // bypass lamp and dimming

private:
    RackProcessor& processor;
    const int unit, position;
    const bool expanded;
    std::unique_ptr<UnitPanel> panel;
    RackKey openKey { "Open" }, upKey { "Up", RackKey::Glyph::up }, downKey { "Down", RackKey::Glyph::down },
            powerKey { "Bypass", RackKey::Glyph::power };
};

// The whole rack at design width 1260; its height follows the expanded unit.
class RackView : public juce::Component,
                 private juce::Timer
{
public:
    static constexpr int designWidth = 1260, topHeight = 44, footerHeight = 26, gap = 8;

    explicit RackView (RackProcessor&);
    ~RackView() override;
    void rebuild();
    int getDesignHeight() const { return designHeight; }
    void paint (juce::Graphics&) override;
    void resized() override;
    std::function<void()> onHeightChanged;

private:
    void timerCallback() override;
    void showActivation (bool show);
    void layoutChrome();

    RackProcessor& processor;
    // One activation for the whole rack (site product "propartnerrack"); the units share it.
    juce::SharedResourcePointer<rba::Activation> licence;
    std::unique_ptr<rba::ActivationBadge> badge;
    std::unique_ptr<rba::ActivationPanel> activation;
    std::unique_ptr<rba::UpdateBanner> update;
    juce::OwnedArray<RackSlot> slots;
    int designHeight = 0;
};

class RackEditor : public juce::AudioProcessorEditor,
                   private juce::ChangeListener
{
public:
    explicit RackEditor (RackProcessor&);
    ~RackEditor() override;
    void resized() override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void applyHeight();

    RackProcessor& processor;
    juce::TooltipWindow tooltips { this, 600 };
    RackView view;
    float scale = 0.8f, openScale = 0.8f;
    bool autoSizing = false;   // a size change made by the rack itself, not by the user (not remembered)

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RackEditor)
};
