#pragma once
#include "Widgets.h"
#include <rba/ParamValue.h>

// Obsidian controls for the Surgical Partner Pack. Drawn as vectors, so they stay sharp at any
// window size (the whole view is scaled as one).

// Glossy black knob with metal sides and a glowing rose value arc. Label and value under it.
class ObsidianKnob : public juce::Slider
{
public:
    ObsidianKnob (APVTS& state, const char* paramId, const juce::String& label, bool big = false);
    void paint (juce::Graphics&) override;
    void resized() override;

    juce::String label;
    bool big;
    bool bipolar = false;

private:
    APVTS::SliderAttachment attachment;
    juce::Rectangle<float> knobArea() const;
};

// Pill button that glows rose when on.
class GlowButton : public juce::Button
{
public:
    explicit GlowButton (const juce::String& name) : juce::Button (name) {}
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    juce::String caption;          // replaces the text when set
    bool outlined = false;         // rose outline (Learn)
    float progress = -1.0f;        // 0..1 fill (Learn), < 0 none
};

// Live / Natural / Linear.
class SegmentedChoice : public juce::Component,
                        public juce::SettableTooltipClient
{
public:
    SegmentedChoice (APVTS&, const char* paramId);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }

private:
    int indexAt (juce::Point<float>) const;
    APVTS& state;
    juce::String id;
    juce::StringArray items;
    juce::ParameterAttachment attachment;
    int hover = -1;
};

// The Raz Burg AudioCrafts mark plus the brand line, for the Obsidian header.
void drawObsidianPanel (juce::Graphics&, juce::Rectangle<float> body);
void drawRackSide (juce::Graphics&, juce::Rectangle<float> side, bool left);
void drawRecessedGlass (juce::Graphics&, juce::Rectangle<float> area, float corner);
