#include "RackWidgets.h"
#include <random>

namespace
{
    constexpr float startAngle = juce::MathConstants<float>::pi * 1.25f;   // 7 o'clock
    constexpr float endAngle   = juce::MathConstants<float>::pi * 2.75f;   // 5 o'clock

    // The slider is only the mouse target; the knob is painted by ChromeKnob itself.
    struct InvisibleSlider : juce::LookAndFeel_V4
    {
        void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override {}
    };
    InvisibleSlider& invisible() { static InvisibleSlider l; return l; }

    juce::Point<float> polar (juce::Point<float> c, float radius, float angle)
    {
        return { c.x + radius * std::sin (angle), c.y - radius * std::cos (angle) };
    }
}

//==============================================================================
ChromeKnob::ChromeKnob (APVTS& s, const juce::String& paramID, const juce::String& t, Size sz)
    : state (s), title (t), size (sz)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (startAngle, endAngle, true);
    slider.setLookAndFeel (&invisible());
    slider.setMouseDragSensitivity (220);
    slider.setVelocityBasedMode (false);
    slider.setVelocityModeParameters (0.6, 1, 0.05, true,
                                      (juce::ModifierKeys::Flags) (juce::ModifierKeys::shiftModifier | juce::ModifierKeys::commandModifier
                                                                   | juce::ModifierKeys::ctrlModifier | juce::ModifierKeys::altModifier));
    slider.onValueChange = [this] { repaint(); };
    slider.onDragStart = [this] { repaint(); };
    slider.onDragEnd = [this] { repaint(); };
    addAndMakeVisible (slider);
    bind (paramID);
}

void ChromeKnob::bind (const juce::String& paramID)
{
    attachment.reset();
    param = state.getParameter (paramID);
    jassert (param != nullptr);
    attachment = std::make_unique<APVTS::SliderAttachment> (state, paramID, slider);
    slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
    repaint();
}

void ChromeKnob::setDimmed (bool d, const juce::String& caption)
{
    dimmed = d;
    dimCaption = caption;
    slider.setEnabled (! d);
    repaint();
}

float ChromeKnob::diameter() const
{
    switch (size)
    {
        case Size::large:  return 96.0f;
        case Size::medium: return 66.0f;
        case Size::small:  return 46.0f;
    }
    return 66.0f;
}

juce::Rectangle<float> ChromeKnob::dialArea() const
{
    const float d = diameter();
    const float top = size == Size::small ? 14.0f : 20.0f;
    return juce::Rectangle<float> (d, d).withCentre ({ (float) getWidth() * 0.5f, top + d * 0.5f });
}

void ChromeKnob::resized()
{
    slider.setBounds (dialArea().expanded (6.0f).toNearestInt());
}

void ChromeKnob::paint (juce::Graphics& g)
{
    const auto area = dialArea();
    const auto c = area.getCentre();
    const float R = area.getWidth() * 0.5f;
    const float pos = (float) slider.valueToProportionOfLength (slider.getValue());
    const float angle = startAngle + pos * (endAngle - startAngle);
    const float alpha = dimmed ? 0.45f : 1.0f;

    // Scale: dots and labels printed on the panel around the skirt.
    juce::StringArray labels = scaleLabels;
    if (labels.isEmpty())
    {
        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (param))
            labels = choice->choices;
        else
            labels = { "0", "2", "4", "6", "8", "10" };
    }
    const int steps = labels.size();
    const float labelSize = size == Size::large ? 10.5f : (size == Size::medium ? 9.5f : 8.5f);
    g.setFont (Theme::font (labelSize, true));
    for (int i = 0; i < steps; ++i)
    {
        const float t = steps > 1 ? (float) i / (float) (steps - 1) : 0.5f;
        const float a = startAngle + t * (endAngle - startAngle);
        g.setColour (Theme::legend.withAlpha (0.85f * alpha));
        g.fillEllipse (juce::Rectangle<float> (2.6f, 2.6f).withCentre (polar (c, R * 1.08f, a)));
        // Push wide labels out sideways so they never touch the skirt.
        const float textW = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), labels[i]);
        const auto p = polar (c, R * 1.08f + labelSize * 0.95f + textW * 0.5f * std::abs (std::sin (a)), a);
        g.setColour (Theme::scale.withAlpha (alpha));
        g.drawText (labels[i], juce::Rectangle<float> (textW + 8.0f, labelSize + 2.0f).withCentre (p), juce::Justification::centred, false);
    }
    // Minor ticks between labelled positions (continuous knobs only).
    if (dynamic_cast<juce::AudioParameterChoice*> (param) == nullptr && steps > 1)
    {
        g.setColour (Theme::legend.withAlpha (0.35f * alpha));
        const int minor = (steps - 1) * 4;
        for (int i = 0; i <= minor; ++i)
        {
            const float a = startAngle + (float) i / (float) minor * (endAngle - startAngle);
            g.fillEllipse (juce::Rectangle<float> (1.4f, 1.4f).withCentre (polar (c, R * 1.08f, a)));
        }
    }

    // Shadow under the knob.
    g.setColour (juce::Colours::black.withAlpha (0.45f * alpha));
    g.fillEllipse (area.expanded (2.0f).translated (1.5f, 3.0f));

    // Black skirt with a thin pointer line.
    const auto skirt = area.reduced (R * 0.02f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2a2b2e), c.x, skirt.getY(),
                                             juce::Colour (0xff09090a), c.x, skirt.getBottom(), false));
    g.fillEllipse (skirt);
    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.drawEllipse (skirt.reduced (0.5f), 1.0f);
    g.setColour (Theme::legend.withAlpha (alpha));
    g.drawLine (juce::Line<float> (polar (c, R * 0.70f, angle), polar (c, R * 0.97f, angle)), size == Size::small ? 1.6f : 2.2f);

    // Chrome cap: knurled rim, brushed face.
    const float capR = R * 0.66f;
    const auto cap = juce::Rectangle<float> (capR * 2.0f, capR * 2.0f).withCentre (c);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff4f5f6), cap.getX(), cap.getY(),
                                             juce::Colour (0xff6a6d72), cap.getRight(), cap.getBottom(), false));
    g.fillEllipse (cap);
    const int knurls = size == Size::large ? 72 : (size == Size::medium ? 56 : 40);
    for (int i = 0; i < knurls; ++i)
    {
        const float a = (float) i / (float) knurls * juce::MathConstants<float>::twoPi + angle;
        const float shade = 0.5f + 0.5f * std::sin (a - 0.8f);
        g.setColour (juce::Colours::black.withAlpha ((0.18f + 0.22f * (1.0f - shade)) * alpha));
        g.drawLine (juce::Line<float> (polar (c, capR * 0.86f, a), polar (c, capR * 0.995f, a)), 1.0f);
    }
    const auto face = cap.reduced (capR * 0.15f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffe9eaec), face.getX(), face.getY(),
                                             juce::Colour (0xff8d9096), face.getRight(), face.getBottom(), false));
    g.fillEllipse (face);
    {
        // Circular brushing: a few faint rings and a soft highlight.
        g.setColour (juce::Colours::white.withAlpha (0.10f * alpha));
        for (float r = 0.2f; r < 1.0f; r += 0.18f)
            g.drawEllipse (face.reduced (face.getWidth() * 0.5f * r), 0.6f);
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.55f), face.getX() + face.getWidth() * 0.3f, face.getY() + face.getHeight() * 0.25f,
                                                 juce::Colours::white.withAlpha (0.0f), face.getCentreX(), face.getCentreY() + face.getHeight() * 0.2f, true));
        g.fillEllipse (face);
    }
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.drawEllipse (cap, 0.8f);
    // Pointer notch on the cap.
    g.setColour (juce::Colour (0xff1a1a1c).withAlpha (alpha));
    g.drawLine (juce::Line<float> (polar (c, capR * 0.25f, angle), polar (c, capR * 0.84f, angle)), size == Size::small ? 1.5f : 2.0f);

    if (dimmed)
    {
        g.setColour (Theme::panel.withAlpha (0.35f));
        g.fillEllipse (area);
    }

    // Title, or the value while the knob is touched.
    const bool showValue = slider.isMouseButtonDown() || (isMouseOverOrDragging (true) && ! dimmed);
    auto titleArea = juce::Rectangle<float> (0.0f, area.getBottom() + R * 0.30f + labelSize * 0.6f, (float) getWidth(), 16.0f);
    if (showValue && param != nullptr)
    {
        auto text = param->getCurrentValueAsText();
        bool hasLetters = false;
        for (auto ch : text) hasLetters = hasLetters || juce::CharacterFunctions::isLetter (ch);
        if (! hasLetters && param->getLabel().isNotEmpty())
            text << " " << param->getLabel();
        g.setColour (Theme::amber);
        g.setFont (Theme::font (size == Size::small ? 11.0f : 12.5f, true));
        g.drawText (text, titleArea, juce::Justification::centred, false);
    }
    else
    {
        g.setColour (Theme::legend.withAlpha (dimmed ? 0.6f : 1.0f));
        g.setFont (Theme::caps (size == Size::small ? 9.5f : 11.0f, 0.1f));
        g.drawText (dimmed && dimCaption.isNotEmpty() ? title + "  " + dimCaption : title, titleArea, juce::Justification::centred, false);
    }
}

//==============================================================================
NeedleMeter::NeedleMeter (Scale s, const juce::String& cap, const juce::String& l, const juce::String& r)
    : scale (s), caption (cap), left (l), right (r) {}

void NeedleMeter::setValue (float v)
{
    target = v;
    // Mechanical ballistics (~300 ms) at the 30 Hz refresh.
    shown += (target - shown) * 0.28f;
    repaint();
}

float NeedleMeter::valueToAngle (float v) const
{
    constexpr float sweep = 0.72f;   // radians each side of centre
    if (scale == Scale::gainReduction)
    {
        const float t = 1.0f - std::sqrt (juce::jlimit (0.0f, 20.0f, v) / 20.0f);   // 0 dB at the right
        return -sweep + 2.0f * sweep * t;
    }
    return juce::jlimit (-1.0f, 1.0f, v) * sweep;
}

void NeedleMeter::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();

    // Bezel and recessed window.
    g.setColour (juce::Colour (0xff111213));
    g.fillRoundedRectangle (bounds, 5.0f);
    auto face = bounds.reduced (5.0f);
    g.setGradientFill (juce::ColourGradient (Theme::vuFace.brighter (0.06f), face.getCentreX(), face.getY() + face.getHeight() * 0.55f,
                                             Theme::vuFaceEdge, face.getX(), face.getBottom(), true));
    g.fillRoundedRectangle (face, 3.0f);

    // Scale arc.
    const juce::Point<float> pivot { face.getCentreX(), face.getBottom() + face.getHeight() * 0.30f };
    const float radius = face.getHeight() * 0.92f;
    juce::Path arc;
    arc.addCentredArc (pivot.x, pivot.y, radius, radius, 0.0f, valueToAngle (scale == Scale::gainReduction ? 20.0f : -1.0f),
                       valueToAngle (scale == Scale::gainReduction ? 0.0f : 1.0f), true);
    g.setColour (Theme::vuInk);
    g.strokePath (arc, juce::PathStrokeType (1.2f));

    g.setFont (Theme::font (juce::jlimit (9.0f, 13.0f, face.getHeight() * 0.075f), true));
    auto tick = [&] (float value, const juce::String& label, bool major, juce::Colour colour)
    {
        const float a = valueToAngle (value);
        g.setColour (colour);
        g.drawLine (juce::Line<float> (polar (pivot, radius, a), polar (pivot, radius + (major ? 7.0f : 4.0f), a)), major ? 1.4f : 1.0f);
        if (label.isNotEmpty())
            g.drawText (label, juce::Rectangle<float> (30.0f, 12.0f).withCentre (polar (pivot, radius + 15.0f, a)), juce::Justification::centred, false);
    };

    if (scale == Scale::gainReduction)
    {
        for (float v : { 0.0f, 1.0f, 2.0f, 3.0f, 5.0f, 7.0f, 10.0f, 15.0f, 20.0f })
            tick (v, juce::String ((int) v), true, v >= 10.0f ? Theme::vuRed : Theme::vuInk);
        for (float v : { 0.5f, 1.5f, 2.5f, 4.0f, 6.0f, 8.5f, 12.5f, 17.5f })
            tick (v, {}, false, Theme::vuInk);
        // Red band from 10 dB.
        juce::Path red;
        red.addCentredArc (pivot.x, pivot.y, radius + 2.5f, radius + 2.5f, 0.0f, valueToAngle (20.0f), valueToAngle (10.0f), true);
        g.setColour (Theme::vuRed);
        g.strokePath (red, juce::PathStrokeType (3.0f));
    }
    else
    {
        for (int i = -4; i <= 4; ++i)
            tick ((float) i / 4.0f, {}, i % 2 == 0, i < 0 ? Theme::vuRed : Theme::vuInk);
        g.setColour (Theme::vuRed);
        g.setFont (Theme::caps (juce::jmax (8.5f, face.getHeight() * 0.10f)));
        g.drawText (left, juce::Rectangle<float> (face.getX() + 6.0f, face.getY() + 4.0f, face.getWidth() * 0.5f, 14.0f), juce::Justification::centredLeft, false);
        g.setColour (Theme::vuInk);
        g.drawText (right, juce::Rectangle<float> (face.getCentreX(), face.getY() + 4.0f, face.getWidth() * 0.5f - 6.0f, 14.0f), juce::Justification::centredRight, false);
    }

    // Caption and readout.
    g.setColour (Theme::vuInk);
    g.setFont (Theme::caps (juce::jlimit (10.0f, 13.0f, face.getHeight() * 0.075f), 0.14f));
    g.drawText (caption, face.withTrimmedTop (face.getHeight() * 0.58f).withHeight (face.getHeight() * 0.14f), juce::Justification::centred, false);
    if (readout.isNotEmpty())
    {
        g.setFont (Theme::font (juce::jlimit (9.0f, 12.0f, face.getHeight() * 0.07f)));
        g.setColour (Theme::vuInk.withAlpha (0.75f));
        g.drawText (readout, face.withTrimmedTop (face.getHeight() * 0.72f).withHeight (face.getHeight() * 0.12f), juce::Justification::centred, false);
    }

    // Needle.
    {
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (face.toNearestInt());
        const float a = valueToAngle (shown);
        g.setColour (juce::Colours::black.withAlpha (0.18f));
        g.drawLine (juce::Line<float> (pivot.translated (3.0f, 2.0f), polar (pivot, radius + 6.0f, a).translated (3.0f, 2.0f)), 1.6f);
        g.setColour (juce::Colour (0xff17140f));
        g.drawLine (juce::Line<float> (pivot, polar (pivot, radius + 6.0f, a)), 1.4f);
    }

    // Glass: warm backlight glow and a reflection.
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.20f), face.getX(), face.getY(),
                                             juce::Colours::white.withAlpha (0.0f), face.getX(), face.getCentreY(), false));
    g.fillRoundedRectangle (face, 3.0f);
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.drawRoundedRectangle (face, 3.0f, 1.5f);
}

//==============================================================================
void LedLadder::setLevel (float peak)
{
    const float db = juce::Decibels::gainToDecibels (peak, -100.0f);
    levelDb = db > levelDb ? db : juce::jmax (db, levelDb - 1.6f);   // ~48 dB/s fall at 30 Hz
    if (db >= holdDb) { holdDb = db; holdFrames = 45; }
    else if (--holdFrames <= 0) holdDb = juce::jmax (levelDb, holdDb - 1.2f);
    repaint();
}

void LedLadder::paint (juce::Graphics& g)
{
    static const float steps[] = { -48, -40, -32, -26, -20, -16, -12, -9, -6, -4, -2, -1, 0, 1 };
    constexpr int numLeds = (int) (sizeof (steps) / sizeof (steps[0]));
    auto b = getLocalBounds().toFloat();
    auto captionArea = b.removeFromBottom (16.0f);

    auto well = b.withSizeKeepingCentre (14.0f, b.getHeight());
    g.setColour (juce::Colour (0xff0b0b0c));
    g.fillRoundedRectangle (well, 3.0f);
    const float cell = (well.getHeight() - 6.0f) / (float) numLeds;
    for (int i = 0; i < numLeds; ++i)
    {
        const auto led = juce::Rectangle<float> (well.getX() + 3.0f, well.getBottom() - 3.0f - cell * (float) (i + 1) + 1.0f,
                                                 well.getWidth() - 6.0f, cell - 2.0f);
        const auto colour = steps[i] >= 0.0f ? Theme::ledRed : (steps[i] >= -6.0f ? Theme::ledYellow : Theme::ledGreen);
        const bool lit = levelDb >= steps[i] || (holdDb >= steps[i] && holdDb < (i + 1 < numLeds ? steps[i + 1] : 99.0f));
        g.setColour (lit ? colour : colour.withAlpha (0.12f));
        g.fillRoundedRectangle (led, 1.0f);
        if (lit)
        {
            g.setColour (colour.withAlpha (0.25f));
            g.fillRoundedRectangle (led.expanded (1.5f), 2.0f);
        }
    }
    // dB legend on the left.
    g.setFont (Theme::font (8.0f, true));
    g.setColour (Theme::scale);
    for (int i : { 0, 4, 6, 8, 12 })
    {
        const float y = well.getBottom() - 3.0f - cell * ((float) i + 0.5f);
        g.drawText (juce::String ((int) steps[i]), juce::Rectangle<float> (well.getX() - 24.0f, y - 5.0f, 21.0f, 10.0f), juce::Justification::centredRight, false);
    }
    g.setColour (Theme::legend);
    g.setFont (Theme::caps (9.0f));
    g.drawText (caption, captionArea, juce::Justification::centred, false);
}

//==============================================================================
void LampButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    auto b = getLocalBounds().toFloat();
    auto labelArea = b.removeFromBottom (14.0f);
    const auto key = b.withSizeKeepingCentre (24.0f, 22.0f).withY (b.getY() + 10.0f);
    const bool on = getToggleState();
    const float alpha = isEnabled() ? 1.0f : 0.4f;

    // Lamp above the key.
    const auto lamp = juce::Rectangle<float> (8.0f, 4.0f).withCentre ({ key.getCentreX(), b.getY() + 3.5f });
    if (on)
    {
        g.setColour (Theme::amber.withAlpha (0.35f * alpha));
        g.fillRoundedRectangle (lamp.expanded (3.0f, 2.5f), 3.0f);
    }
    g.setColour ((on ? Theme::amber : Theme::amberDim).withAlpha (alpha));
    g.fillRoundedRectangle (lamp, 1.5f);

    // Square key.
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (key.translated (0.0f, 2.0f), 3.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (down ? 0xff2a2c2f : 0xff4a4d52), key.getX(), key.getY(),
                                             juce::Colour (0xff1f2023), key.getX(), key.getBottom(), false));
    g.fillRoundedRectangle (key, 3.0f);
    g.setColour (juce::Colours::white.withAlpha (highlighted ? 0.28f : 0.14f));
    g.drawRoundedRectangle (key.reduced (0.5f), 3.0f, 1.0f);
    g.setColour (juce::Colours::black.withAlpha (0.25f));
    g.fillRoundedRectangle (key.reduced (5.0f), 2.0f);

    g.setColour (Theme::legend.withAlpha (alpha));
    g.setFont (Theme::caps (9.0f, 0.08f));
    g.drawText (getButtonText(), labelArea, juce::Justification::centred, false);
}

//==============================================================================
void BatSwitch::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    auto b = getLocalBounds().toFloat();
    auto titleArea = b.removeFromBottom (14.0f);
    const bool isUp = getToggleState();
    const auto upArea = b.removeFromTop (12.0f), downArea = b.removeFromBottom (12.0f);
    const auto c = b.getCentre();

    g.setFont (Theme::caps (8.5f, 0.06f));
    g.setColour (isUp ? Theme::amber : Theme::scale);
    g.drawText (up, upArea, juce::Justification::centred, false);
    g.setColour (! isUp ? Theme::amber : Theme::scale);
    g.drawText (down, downArea, juce::Justification::centred, false);

    // Hex nut and the bat lever.
    const float nut = juce::jmin (b.getWidth(), b.getHeight()) * 0.36f;
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffd9dadc), c.x - nut, c.y - nut, juce::Colour (0xff55585d), c.x + nut, c.y + nut, false));
    g.fillEllipse (juce::Rectangle<float> (nut * 2.0f, nut * 2.0f).withCentre (c));
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.drawEllipse (juce::Rectangle<float> (nut * 2.0f, nut * 2.0f).withCentre (c), 0.8f);
    const float dir = isUp ? -1.0f : 1.0f;
    const auto tip = juce::Point<float> (c.x, c.y + dir * nut * 0.95f);
    juce::Path lever;
    lever.startNewSubPath (c);
    lever.lineTo (tip);
    g.setColour (juce::Colour (0xff3b3d41));
    g.strokePath (lever, juce::PathStrokeType (nut * 0.62f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (juce::Colour (highlighted ? 0xfff8f9fa : 0xffe2e3e5));
    g.strokePath (lever, juce::PathStrokeType (nut * 0.44f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (juce::Colours::white);
    g.fillEllipse (juce::Rectangle<float> (nut * 0.34f, nut * 0.34f).withCentre (tip.translated (-nut * 0.06f, -dir * nut * 0.05f)));

    g.setColour (Theme::legend);
    g.setFont (Theme::caps (9.0f, 0.08f));
    g.drawText (title, titleArea, juce::Justification::centred, false);
}

//==============================================================================
namespace Rack
{
    void paintBrushed (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour base, int seed)
    {
        g.setGradientFill (juce::ColourGradient (base.brighter (0.07f), area.getX(), area.getY(),
                                                 base.darker (0.12f), area.getX(), area.getBottom(), false));
        g.fillRect (area);
        std::mt19937 rng ((unsigned) seed);
        std::uniform_real_distribution<float> u (0.0f, 1.0f);
        for (float y = area.getY(); y < area.getBottom(); y += 1.0f)
        {
            const float a = 0.015f + 0.035f * u (rng);
            g.setColour ((u (rng) > 0.5f ? juce::Colours::white : juce::Colours::black).withAlpha (a));
            const float x0 = area.getX() + u (rng) * area.getWidth() * 0.2f;
            g.drawHorizontalLine ((int) y, x0, area.getRight() - u (rng) * area.getWidth() * 0.2f);
        }
    }

    void paintScrew (juce::Graphics& g, juce::Point<float> c, float r, float angle)
    {
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillEllipse (juce::Rectangle<float> (r * 2.3f, r * 2.3f).withCentre (c.translated (0.5f, 1.0f)));
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffcfd1d4), c.x - r, c.y - r, juce::Colour (0xff4b4e53), c.x + r, c.y + r, false));
        g.fillEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c));
        g.setColour (juce::Colour (0xff1c1d1f));
        g.drawLine (juce::Line<float> (polar (c, r * 0.75f, angle), polar (c, r * 0.75f, angle + juce::MathConstants<float>::pi)), r * 0.32f);
    }

    void paintSection (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& title)
    {
        g.setColour (juce::Colours::black.withAlpha (0.18f));
        g.fillRoundedRectangle (area, 8.0f);
        g.setColour (juce::Colours::white.withAlpha (0.30f));
        g.drawRoundedRectangle (area, 8.0f, 1.2f);
        if (title.isNotEmpty())
        {
            g.setColour (Theme::legend);
            g.setFont (Theme::caps (11.0f, 0.18f));
            g.drawText (title, area.withHeight (22.0f).translated (0.0f, 4.0f), juce::Justification::centred, false);
        }
    }

    void paintEar (juce::Graphics& g, juce::Rectangle<float> ear, bool leftSide)
    {
        paintBrushed (g, ear, Theme::panel.darker (0.15f), leftSide ? 11 : 12);
        g.setColour (juce::Colours::black.withAlpha (0.4f));
        g.drawLine (leftSide ? ear.getRight() : ear.getX(), ear.getY(), leftSide ? ear.getRight() : ear.getX(), ear.getBottom(), 1.5f);
        for (float t : { 0.12f, 0.88f })
        {
            const auto slot = juce::Rectangle<float> (13.0f, 22.0f).withCentre ({ ear.getCentreX(), ear.getY() + ear.getHeight() * t });
            g.setColour (juce::Colour (0xff0c0c0d));
            g.fillRoundedRectangle (slot, 6.5f);
            paintScrew (g, slot.getCentre(), 6.0f, leftSide ? 0.6f : -0.4f);
        }
    }
}
