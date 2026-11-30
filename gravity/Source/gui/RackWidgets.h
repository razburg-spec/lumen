#pragma once
#include "Widgets.h"

// Controls in the style of rack hardware: chrome knobs on scaled black skirts, backlit needle
// meters, LED ladders, lit square push buttons and bat toggle switches.

// Chrome knob with a black skirt and a printed scale. Works for continuous parameters (numbers
// around the scale) and choice parameters (one label per position, the knob clicks between them).
// Double-click resets; Shift/Cmd/Ctrl/Alt-drag is fine adjustment. Shows the value while dragged.
class ChromeKnob : public juce::Component
{
public:
    enum class Size { large, medium, small };

    ChromeKnob (APVTS&, const juce::String& paramID, const juce::String& title, Size = Size::medium);

    // Point the knob at another parameter (Release <-> Sync note).
    void bind (const juce::String& paramID);
    // Labels printed around the scale (evenly spread). Empty = automatic from the parameter.
    void setScaleLabels (const juce::StringArray& labels) { scaleLabels = labels; repaint(); }
    void setDimmed (bool d, const juce::String& caption = {});
    bool isDimmed() const noexcept { return dimmed; }
    // Compact: no printed numbers around the scale (the collapsed rack strip).
    void setCompact (bool c) { compact = c; repaint(); }
    juce::Rectangle<float> getDialBounds() const { return dialArea(); }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }

    juce::Slider slider;

private:
    juce::Rectangle<float> dialArea() const;
    float diameter() const;

    APVTS& state;
    juce::RangedAudioParameter* param = nullptr;
    juce::String title, dimCaption;
    juce::StringArray scaleLabels;
    Size size;
    bool dimmed = false, compact = false;
    std::unique_ptr<APVTS::SliderAttachment> attachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChromeKnob)
};

// Backlit needle meter on a cream face.
class NeedleMeter : public juce::Component
{
public:
    enum class Scale { gainReduction, balance };

    NeedleMeter (Scale, const juce::String& caption, const juce::String& leftLegend = {}, const juce::String& rightLegend = {});

    // gainReduction: positive dB of reduction. balance: -1 (left) .. +1 (right).
    void setValue (float v);
    void setReadout (const juce::String& s) { readout = s; }
    void paint (juce::Graphics&) override;

private:
    float valueToAngle (float v) const;

    Scale scale;
    juce::String caption, left, right, readout;
    float shown = 0.0f, target = 0.0f;
};

// Vertical LED ladder with a dB legend (input / output level).
class LedLadder : public juce::Component
{
public:
    explicit LedLadder (const juce::String& caption) : caption (caption) {}
    void setLevel (float linearPeak);
    void paint (juce::Graphics&) override;

private:
    juce::String caption;
    float levelDb = -100.0f, holdDb = -100.0f;
    int holdFrames = 0;
};

// Small square push button with a lamp, label underneath.
class LampButton : public juce::ToggleButton
{
public:
    explicit LampButton (const juce::String& label) { setButtonText (label); setClickingTogglesState (true); }
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
};

// Two-position bat toggle switch with a legend above (on) and below (off).
class BatSwitch : public juce::ToggleButton
{
public:
    BatSwitch (const juce::String& upLegend, const juce::String& downLegend, const juce::String& title)
        : up (upLegend), down (downLegend), title (title) { setClickingTogglesState (true); }
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    juce::String up, down, title;
};

// Panel drawing helpers.
namespace Rack
{
    void paintFaceplate (juce::Graphics&, juce::Rectangle<float> area);
    void paintBrushed (juce::Graphics&, juce::Rectangle<float> area, juce::Colour base, int seed);
    void paintKnobBody (juce::Graphics&, juce::Rectangle<float> area, float angle, float scaleFactor, float alpha);
    void paintScrew (juce::Graphics&, juce::Point<float> centre, float radius, float angle);
    void paintSection (juce::Graphics&, juce::Rectangle<float> area, const juce::String& title);
    void paintEar (juce::Graphics&, juce::Rectangle<float> ear, bool leftSide);
    void paintSectionTitle (juce::Graphics&, juce::Rectangle<float> area, const juce::String& title);
    const juce::Image& panelImage();
    const juce::Image& stripImage();   // the collapsed rack strip (tools/render3d/panel.py)
    juce::Font seriesFont (float height);   // Pro Partner Pack typeface (Michroma, SIL OFL)   // the rendered rack unit (tools/render3d/panel.py)
}
