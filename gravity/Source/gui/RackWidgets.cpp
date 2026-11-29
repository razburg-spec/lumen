#include "RackWidgets.h"
#include <random>
#include <map>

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
        case Size::large:  return 88.0f;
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
        g.fillEllipse (juce::Rectangle<float> (2.6f, 2.6f).withCentre (polar (c, R * 1.16f, a)));
        // Push wide labels out sideways so they never touch the skirt.
        const float textW = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), labels[i]);
        const auto p = polar (c, R * 1.16f + labelSize * 0.95f + textW * 0.5f * std::abs (std::sin (a)), a);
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
            g.fillEllipse (juce::Rectangle<float> (1.4f, 1.4f).withCentre (polar (c, R * 1.16f, a)));
        }
    }

    Rack::paintKnobBody (g, area, angle, size == Size::small ? 0.7f : (size == Size::large ? 1.3f : 1.0f), alpha);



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
        g.setColour (Theme::amberInk);
        g.setFont (Theme::font (size == Size::small ? 11.0f : 12.5f, true));
        g.drawText (text, titleArea, juce::Justification::centred, false);
    }
    else
    {
        g.setColour (Theme::legend.withAlpha (dimmed ? 0.6f : 1.0f));
        g.setFont (Theme::label (size == Size::small ? 11.5f : 13.0f));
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

    // Bezel: black frame with a thin chrome ring, then the recessed, backlit face.
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillRoundedRectangle (bounds.translated (1.5f, 3.0f), 6.0f);
    g.setColour (juce::Colour (0xff0d0d0e));
    g.fillRoundedRectangle (bounds, 6.0f);
    auto ring = bounds.reduced (3.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffd6d8db), ring.getX(), ring.getY(),
                                             juce::Colour (0xff4a4c50), ring.getRight(), ring.getBottom(), false));
    g.drawRoundedRectangle (ring, 4.0f, 2.0f);
    auto face = bounds.reduced (6.5f);
    g.setColour (Theme::vuFaceEdge.darker (0.25f));
    g.fillRoundedRectangle (face, 3.0f);
    // Lamps sit behind the bottom of the face: a warm hot spot that falls off towards the corners.
    g.setGradientFill (juce::ColourGradient (Theme::vuFace.brighter (0.12f), face.getCentreX(), face.getBottom() - face.getHeight() * 0.18f,
                                             Theme::vuFaceEdge.darker (0.05f), face.getX() - face.getWidth() * 0.05f, face.getY(), true));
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

    // Needle pivot cover.
    {
        const auto hub = juce::Rectangle<float> (face.getHeight() * 0.34f, face.getHeight() * 0.34f).withCentre ({ face.getCentreX(), face.getBottom() + face.getHeight() * 0.06f });
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (face.toNearestInt());
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3632), hub.getCentreX(), hub.getY(), juce::Colour (0xff0e0d0c), hub.getCentreX(), hub.getCentreY(), false));
        g.fillEllipse (hub);
    }

    // Glass: recess shadow along the top, a diagonal reflection, and the edge of the window.
    {
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (face.toNearestInt());
        g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.38f), face.getX(), face.getY(),
                                                 juce::Colours::black.withAlpha (0.0f), face.getX(), face.getY() + 14.0f, false));
        g.fillRect (face.withHeight (14.0f));
        g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.22f), face.getX(), face.getCentreY(),
                                                 juce::Colours::black.withAlpha (0.0f), face.getX() + 16.0f, face.getCentreY(), false));
        g.fillRect (face.withWidth (16.0f));
        juce::Path glare;
        glare.startNewSubPath (face.getX() + face.getWidth() * 0.08f, face.getY());
        glare.lineTo (face.getX() + face.getWidth() * 0.46f, face.getY());
        glare.lineTo (face.getX() + face.getWidth() * 0.18f, face.getBottom());
        glare.lineTo (face.getX() - face.getWidth() * 0.20f, face.getBottom());
        glare.closeSubPath();
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.16f), face.getX(), face.getY(),
                                                 juce::Colours::white.withAlpha (0.0f), face.getX() + face.getWidth() * 0.35f, face.getBottom(), false));
        g.fillPath (glare);
    }
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.drawRoundedRectangle (face, 3.0f, 1.2f);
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
        if (lit)
        {
            g.setColour (colour.withAlpha (0.28f));
            g.fillRoundedRectangle (led.expanded (2.0f), 2.5f);
        }
        // Lens: lit = bright centre, dark = the coloured plastic barely visible.
        const auto body = lit ? colour : colour.darker (0.2f).withMultipliedSaturation (0.6f).withAlpha (0.22f);
        g.setGradientFill (juce::ColourGradient (lit ? colour.brighter (0.6f) : body.brighter (0.2f), led.getCentreX(), led.getY(),
                                                 lit ? colour.darker (0.25f) : body, led.getCentreX(), led.getBottom(), false));
        g.fillRoundedRectangle (led, 1.2f);
        g.setColour (juce::Colours::white.withAlpha (lit ? 0.55f : 0.10f));
        g.fillRoundedRectangle (led.withHeight (led.getHeight() * 0.3f).reduced (led.getWidth() * 0.18f, 0.0f).translated (0.0f, 0.6f), 1.0f);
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
    g.setFont (Theme::label (11.5f));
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

    // Round domed lamp above the key.
    const auto lamp = juce::Rectangle<float> (7.0f, 7.0f).withCentre ({ key.getCentreX(), b.getY() + 3.5f });
    if (on)
    {
        g.setColour (Theme::amber.withAlpha (0.30f * alpha));
        g.fillEllipse (lamp.expanded (4.0f));
    }
    g.setColour (juce::Colours::black.withAlpha (0.7f * alpha));
    g.fillEllipse (lamp.expanded (1.2f));
    g.setGradientFill (juce::ColourGradient ((on ? Theme::amber.brighter (0.5f) : Theme::amberDim.brighter (0.3f)).withAlpha (alpha), lamp.getCentreX(), lamp.getY() + 1.5f,
                                             (on ? Theme::amber.darker (0.3f) : Theme::amberDim.darker (0.4f)).withAlpha (alpha), lamp.getCentreX(), lamp.getBottom(), true));
    g.fillEllipse (lamp);
    g.setColour (juce::Colours::white.withAlpha ((on ? 0.7f : 0.25f) * alpha));
    g.fillEllipse (juce::Rectangle<float> (2.4f, 1.6f).withCentre ({ lamp.getCentreX() - 0.8f, lamp.getY() + 2.0f }));

    // Raised square key: shadow, side wall, then the satin top. Pressed keys sit lower.
    const float wall = (down || on) ? 2.0f : 4.0f;
    const auto topFace = key.translated (0.0f, (down || on) ? 2.0f : 0.0f);
    g.setColour (juce::Colours::black.withAlpha (0.55f * alpha));
    g.fillRoundedRectangle (key.withHeight (key.getHeight() + 4.0f).translated (1.5f, 2.0f).expanded (1.0f), 3.5f);
    g.setColour (juce::Colour (0xff141517).withAlpha (alpha));
    g.fillRoundedRectangle (topFace.withHeight (topFace.getHeight() + wall), 3.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff6a6d72).withAlpha (alpha), topFace.getX(), topFace.getY(),
                                             juce::Colour (0xff2c2e31).withAlpha (alpha), topFace.getX(), topFace.getBottom(), false));
    g.fillRoundedRectangle (topFace, 3.0f);
    g.setColour (juce::Colours::white.withAlpha ((highlighted ? 0.45f : 0.30f) * alpha));
    g.drawLine (topFace.getX() + 3.0f, topFace.getY() + 0.8f, topFace.getRight() - 3.0f, topFace.getY() + 0.8f, 1.0f);
    g.setColour (juce::Colours::black.withAlpha (0.18f * alpha));
    g.fillRoundedRectangle (topFace.reduced (5.0f, 4.5f), 2.0f);

    g.setColour (Theme::legend.withAlpha (alpha));
    g.setFont (Theme::label (11.5f));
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
    g.setColour (isUp ? Theme::amberInk : Theme::scale);
    g.drawText (up, upArea, juce::Justification::centred, false);
    g.setColour (! isUp ? Theme::amberInk : Theme::scale);
    g.drawText (down, downArea, juce::Justification::centred, false);

    // Hex nut, threaded bushing and a chrome bat lever, seen from slightly below the panel's top.
    const float nut = juce::jmin (b.getWidth(), b.getHeight()) * 0.24f;
    const float sinE = 0.94f, cosE = 0.34f;
    const float lever = nut * 2.6f;
    const float dir = isUp ? 1.0f : -1.0f;
    const float tilt = 0.80f;   // lever angle from upright
    // Tip position on screen: the lever leans towards the top (up) or towards the viewer (down).
    const auto tip = juce::Point<float> (c.x, c.y - lever * (dir * std::sin (tilt) * sinE + std::cos (tilt) * cosE));

    // Shadow of the lever on the panel.
    {
        const auto sh = juce::Point<float> (c.x + lever * 0.35f, c.y + lever * 0.25f - dir * lever * 0.30f);
        g.setColour (juce::Colours::black.withAlpha (0.30f));
        juce::Path s1; s1.startNewSubPath (c.translated (1.0f, 1.5f)); s1.lineTo (sh);
        g.strokePath (s1, juce::PathStrokeType (nut * 0.55f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    // Hex nut.
    {
        juce::Path hex;
        for (int i = 0; i < 6; ++i)
        {
            const float a = juce::MathConstants<float>::pi / 6.0f + (float) i * juce::MathConstants<float>::pi / 3.0f;
            const juce::Point<float> p (c.x + nut * std::cos (a), c.y + nut * std::sin (a) * sinE);
            if (i == 0) hex.startNewSubPath (p); else hex.lineTo (p);
        }
        hex.closeSubPath();
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillPath (hex, juce::AffineTransform::translation (1.2f, 2.4f));
        g.setColour (juce::Colour (0xff4a4c50));
        g.fillPath (hex, juce::AffineTransform::translation (0.0f, 1.6f));   // side faces
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffeff0f2), c.x - nut, c.y - nut, juce::Colour (0xff6c6f74), c.x + nut, c.y + nut, false));
        g.fillPath (hex);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.strokePath (hex, juce::PathStrokeType (0.7f));
        // Bushing.
        const auto bush = juce::Rectangle<float> (nut * 1.1f, nut * 1.1f * sinE).withCentre (c);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff9fa2a7), bush.getX(), bush.getY(), juce::Colour (0xff2f3134), bush.getRight(), bush.getBottom(), false));
        g.fillEllipse (bush);
        g.setColour (juce::Colour (0xff121314));
        g.fillEllipse (bush.reduced (nut * 0.18f));
    }
    // Lever: a tapered chrome rod with a ball end.
    {
        const float w0 = nut * 0.42f, w1 = nut * 0.30f;
        juce::Path rod;
        rod.startNewSubPath (c.x - w0 * 0.5f, c.y);
        rod.lineTo (tip.x - w1 * 0.5f, tip.y);
        rod.lineTo (tip.x + w1 * 0.5f, tip.y);
        rod.lineTo (c.x + w0 * 0.5f, c.y);
        rod.closeSubPath();
        juce::ColourGradient chrome (juce::Colour (0xff8e9196), c.x - w0 * 0.5f, 0.0f, juce::Colour (0xff3b3d41), c.x + w0 * 0.5f, 0.0f, false);
        chrome.addColour (0.35, juce::Colour (highlighted ? 0xffffffff : 0xfff4f5f7));
        chrome.addColour (0.55, juce::Colour (0xffb9bcc1));
        g.setGradientFill (chrome);
        g.fillPath (rod);
        const float ballR = nut * (isUp ? 0.30f : 0.36f);   // nearer the viewer when down
        const auto ball = juce::Rectangle<float> (ballR * 2.0f, ballR * 2.0f).withCentre (tip);
        g.setGradientFill (juce::ColourGradient (juce::Colours::white, ball.getX() + ballR * 0.6f, ball.getY() + ballR * 0.5f,
                                                 juce::Colour (0xff55585d), ball.getRight(), ball.getBottom(), true));
        g.fillEllipse (ball);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.drawEllipse (ball, 0.6f);
    }

    g.setColour (Theme::legend);
    g.setFont (Theme::label (11.5f));
    g.drawText (title, titleArea, juce::Justification::centred, false);
}

//==============================================================================
namespace Rack
{
    namespace
    {
        // Turned-metal look: brightness varies around the centre with two broad highlights,
        // the way light catches a machined, spun aluminium or chrome surface.
        void paintTurnedMetal (juce::Graphics& g, juce::Rectangle<float> disc, float base, float contrast, float alpha, float rotation = 0.0f)
        {
            constexpr int wedges = 96;
            const auto c = disc.getCentre();
            for (int i = 0; i < wedges; ++i)
            {
                const float a0 = (float) i / wedges * juce::MathConstants<float>::twoPi;
                const float a1 = (float) (i + 1) / wedges * juce::MathConstants<float>::twoPi + 0.01f;
                const float mid = 0.5f * (a0 + a1) + rotation;
                const float b = juce::jlimit (0.0f, 1.0f, base + contrast * (0.65f * std::cos (2.0f * (mid + 0.6f)) + 0.35f * std::cos (mid + 0.6f)));
                juce::Path wedge;
                wedge.addPieSegment (disc, a0, a1, 0.0f);
                g.setColour (juce::Colour::greyLevel (b).withAlpha (alpha));
                g.fillPath (wedge);
            }
            // Fine concentric machining rings.
            g.setColour (juce::Colours::white.withAlpha (0.05f * alpha));
            for (float r = 0.12f; r < 0.98f; r += 0.09f)
                g.drawEllipse (juce::Rectangle<float> (disc.getWidth() * r, disc.getHeight() * r).withCentre (c), 0.5f);
            juce::ignoreUnused (c);
        }


        juce::Image makeFaceplate (int w, int h, int skinIndex)
        {
            juce::Image img (juce::Image::RGB, juce::jmax (1, w), juce::jmax (1, h), true);
            juce::Graphics g (img);
            const auto r = img.getBounds().toFloat();
            const auto base = Theme::panel;
            g.setGradientFill (juce::ColourGradient (base.brighter (Theme::lightPanel ? 0.10f : 0.12f), 0.0f, 0.0f,
                                                     base.darker (Theme::lightPanel ? 0.10f : 0.18f), 0.0f, r.getBottom(), false));
            g.fillRect (r);
            std::mt19937 rng ((unsigned) (skinIndex * 7919 + w * 31 + h));
            std::uniform_real_distribution<float> u (0.0f, 1.0f);
            if (Theme::finish == Theme::Finish::brushed)
            {
                for (int y = 0; y < h; ++y)
                {
                    const float a = (Theme::lightPanel ? 0.03f : 0.02f) + 0.05f * u (rng);
                    g.setColour ((u (rng) > 0.5f ? juce::Colours::white : juce::Colours::black).withAlpha (a));
                    g.drawHorizontalLine (y, u (rng) * r.getWidth() * 0.3f, r.getRight() - u (rng) * r.getWidth() * 0.3f);
                }
            }
            else
            {
                // Hammertone: a fine dimpled texture of soft light and dark flecks.
                const int flecks = w * h / 4;
                for (int i = 0; i < flecks; ++i)
                {
                    const float x = u (rng) * r.getWidth(), y = u (rng) * r.getHeight();
                    const float d = 0.6f + 1.2f * u (rng);
                    g.setColour ((u (rng) > 0.5f ? juce::Colours::white : juce::Colours::black).withAlpha (0.03f + 0.05f * u (rng)));
                    g.fillEllipse (x, y, d, d);
                }
            }
            // Studio light from above: a broad soft highlight across the top third.
            g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.07f), r.getCentreX(), r.getY() - r.getHeight() * 0.2f,
                                                     juce::Colours::white.withAlpha (0.0f), r.getCentreX(), r.getY() + r.getHeight() * 0.6f, true));
            g.fillRect (r);
            return img;
        }
    }

    void paintFaceplate (juce::Graphics& g, juce::Rectangle<float> area)
    {
        static juce::Image cache;
        static int cachedSkin = -1;
        const int w = juce::roundToInt (area.getWidth()), h = juce::roundToInt (area.getHeight());
        if (cache.getWidth() != w || cache.getHeight() != h || cachedSkin != Theme::skin)
        {
            cache = makeFaceplate (w, h, Theme::skin);
            cachedSkin = Theme::skin;
        }
        g.setOpacity (1.0f);   // drawImage uses the current colour's alpha
        g.drawImageAt (cache, juce::roundToInt (area.getX()), juce::roundToInt (area.getY()));
        // Bevelled edges.
        g.setColour (juce::Colours::white.withAlpha (Theme::lightPanel ? 0.45f : 0.16f));
        g.drawHorizontalLine (juce::roundToInt (area.getY()), area.getX(), area.getRight());
        g.drawVerticalLine (juce::roundToInt (area.getX()), area.getY(), area.getBottom());
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.drawHorizontalLine (juce::roundToInt (area.getBottom()) - 1, area.getX(), area.getRight());
        g.drawVerticalLine (juce::roundToInt (area.getRight()) - 1, area.getY(), area.getBottom());
    }

    void paintBrushed (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour, int)
    {
        paintFaceplate (g, area);
    }

    //==========================================================================
    // 3D knob: a small ray tracer renders the knob body once per size (it is rotationally
    // symmetric, so only the pointer moves). The camera looks down at the panel at an angle,
    // so the side wall of the black skirt and the raised chrome cap are visible.
    namespace Knob3D
    {
        struct V { float x, y, z; };
        inline V operator+ (V a, V b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
        inline V operator- (V a, V b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
        inline V operator* (V a, float k) { return { a.x * k, a.y * k, a.z * k }; }
        inline float dot (V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
        inline V norm (V a) { const float l = std::sqrt (dot (a, a)); return l > 0.0f ? a * (1.0f / l) : a; }

        constexpr float elevation = 1.22f;             // radians above the panel (about 70 degrees)
        const float sinE = std::sin (elevation), cosE = std::cos (elevation);
        constexpr float skirtH = 0.46f, capR = 0.64f, capH = 0.94f;
        constexpr float extent = 1.5f;                 // image half-size in knob radii

        inline float rounded (float r, float edgeStart, float edgeEnd)
        {
            const float u = juce::jlimit (0.0f, 1.0f, (r - edgeStart) / (edgeEnd - edgeStart));
            return std::sqrt (juce::jmax (0.0f, 1.0f - u * u * u * u));
        }

        inline float skirtHeight (float r)
        {
            if (r >= 1.0f) return 0.0f;
            const float top = skirtH + 0.05f * (1.0f - juce::jmin (r, 0.9f) / 0.9f);   // gently domed top
            return top * rounded (r, 0.90f, 1.0f);
        }

        inline float capHeight (float r)
        {
            if (r >= capR) return 0.0f;
            const float top = capH + 0.06f * (1.0f - r / capR);                         // spun cone
            return skirtH + (top - skirtH) * rounded (r, capR - 0.07f, capR);
        }

        inline float height (float r) { return juce::jmax (skirtHeight (r), capHeight (r)); }

        // Studio lighting: a large soft box above and slightly to the left, a dimmer one at the right.
        inline float env (V R)
        {
            const V key = norm ({ -0.35f, 0.62f, 0.70f }), fill = norm ({ 0.75f, 0.25f, 0.60f });
            const float k = juce::jmax (0.0f, dot (R, key)), f = juce::jmax (0.0f, dot (R, fill));
            const float sky = juce::jlimit (0.0f, 1.0f, R.z * 0.6f + 0.25f);
            return 0.025f + 0.10f * sky + 1.6f * std::pow (k, 14.0f) + 0.55f * std::pow (k, 3.0f) + 0.35f * std::pow (f, 10.0f);
        }

        inline V reflect (V d, V n) { return d - n * (2.0f * dot (d, n)); }

        juce::Image render (int radiusPx)
        {
            const int size = juce::roundToInt (2.0f * extent * (float) radiusPx);
            juce::Image img (juce::Image::ARGB, size, size, true);
            juce::Image::BitmapData bd (img, juce::Image::BitmapData::writeOnly);
            const V X { 1.0f, 0.0f, 0.0f }, U { 0.0f, sinE, cosE }, E { 0.0f, -cosE, sinE }, D = E * -1.0f;
            const float maxH = capH + 0.08f;
            const float px = 2.0f * extent / (float) size;

            auto shade = [&] (float sx, float sy, float& outR, float& outG, float& outB, float& outA)
            {
                const V O = X * sx + U * sy + E * 3.0f;
                const float t0 = (O.z - maxH) / sinE, t1 = O.z / sinE;
                auto at = [&] (float t) { return O + D * t; };
                // Quick reject: rays whose path never comes within the knob's footprint hit the panel.
                const V a = at (t0), b = at (t1);
                const float minY = juce::jmin (a.y, b.y), maxY = juce::jmax (a.y, b.y);
                const float nearestY = juce::jlimit (minY, maxY, 0.0f);
                bool hit = false;
                float t = t1;
                if (std::abs (a.x) < 1.0f && a.x * a.x + nearestY * nearestY < 1.0f)
                {
                    const float dt = 0.012f;
                    float prev = t0;
                    for (float tt = t0; tt <= t1; tt += dt)
                    {
                        const V p = at (tt);
                        if (p.z <= height (std::sqrt (p.x * p.x + p.y * p.y)))
                        {
                            float lo = prev, hi = tt;
                            for (int i = 0; i < 10; ++i)
                            {
                                const float mid = 0.5f * (lo + hi);
                                const V q = at (mid);
                                (q.z <= height (std::sqrt (q.x * q.x + q.y * q.y)) ? hi : lo) = mid;
                            }
                            t = hi; hit = true;
                            break;
                        }
                        prev = tt;
                    }
                }
                const V p = at (t);
                const float r = std::sqrt (p.x * p.x + p.y * p.y);
                if (! hit || p.z < 0.004f)
                {
                    // Panel: transparent, with the knob's soft cast shadow and a contact shadow.
                    const float dx = p.x - 0.16f, dy = p.y + 0.30f;
                    const float d = std::sqrt (dx * dx + dy * dy);
                    const float cast = 0.62f * (1.0f - juce::jlimit (0.0f, 1.0f, (d - 0.80f) / 0.65f));
                    const float contact = 0.55f * (1.0f - juce::jlimit (0.0f, 1.0f, (r - 1.0f) / 0.10f));
                    outR = outG = outB = 0.0f;
                    outA = juce::jlimit (0.0f, 0.85f, juce::jmax (cast * cast * 1.2f, contact));
                    return;
                }
                // Surface normal from the height profile.
                const float e = 0.0015f;
                const float slope = juce::jlimit (-80.0f, 80.0f, (height (r + e) - height (juce::jmax (0.0f, r - e))) / (2.0f * e));
                const V radial = r > 1.0e-4f ? V { p.x / r, p.y / r, 0.0f } : V { 0.0f, 1.0f, 0.0f };
                const V tangent { -radial.y, radial.x, 0.0f };
                V n = norm ({ -slope * radial.x, -slope * radial.y, 1.0f });
                const float phi = std::atan2 (p.x, p.y);
                const bool onCap = r < capR + 0.002f && p.z > skirtH + 0.01f;
                float col;
                if (onCap)
                {
                    const bool side = r > capR - 0.07f;
                    if (side)   // knurled rim
                        n = norm (n + tangent * (0.55f * std::sin (phi * 64.0f)));
                    // Spun metal: fine concentric grooves spread the reflection along the tangent.
                    float sum = 0.0f;
                    static const float spread[] = { -0.6f, -0.3f, 0.0f, 0.3f, 0.6f };
                    for (float sp : spread)
                    {
                        const V nn = norm (n + tangent * (side ? sp * 0.3f : sp));
                        sum += env (reflect (D, nn));
                    }
                    col = 0.015f + 1.05f * sum / 5.0f;
                    outR = col * 0.95f; outG = col * 0.97f; outB = col * 1.0f;
                }
                else
                {
                    // Glossy black plastic, a little brighter at grazing angles.
                    const float cosV = juce::jmax (0.0f, dot (n, E));
                    const float fres = 0.05f + 0.95f * std::pow (1.0f - cosV, 5.0f);
                    const V R = reflect (D, n);
                    const float lambert = juce::jmax (0.0f, dot (n, norm ({ -0.35f, 0.62f, 0.70f })));
                    const float spec = env (R);
                    const float keyHit = juce::jmax (0.0f, dot (R, norm ({ -0.35f, 0.62f, 0.70f })));
                    col = 0.004f + 0.006f * lambert + spec * (0.025f + 0.5f * fres) + 0.45f * std::pow (keyHit, 60.0f);
                    outR = outG = outB = col;
                }
                outA = 1.0f;
            };

            for (int j = 0; j < size; ++j)
            {
                for (int i = 0; i < size; ++i)
                {
                    float accR = 0, accG = 0, accB = 0, accA = 0;
                    for (int sj = 0; sj < 2; ++sj)
                        for (int si = 0; si < 2; ++si)
                        {
                            const float sx = -extent + ((float) i + 0.25f + 0.5f * (float) si) * px;
                            const float sy = extent - ((float) j + 0.25f + 0.5f * (float) sj) * px;
                            float r_, g_, b_, a_;
                            shade (sx, sy, r_, g_, b_, a_);
                            auto toS = [] (float v) { return std::pow (juce::jlimit (0.0f, 1.0f, v), 1.0f / 2.2f); };
                            accR += toS (r_) * a_; accG += toS (g_) * a_; accB += toS (b_) * a_; accA += a_;
                        }
                    accR *= 0.25f; accG *= 0.25f; accB *= 0.25f; accA *= 0.25f;
                    bd.setPixelColour (i, j, juce::Colour (juce::PixelARGB ((juce::uint8) juce::roundToInt (accA * 255.0f),
                                                                            (juce::uint8) juce::roundToInt (accR * 255.0f),
                                                                            (juce::uint8) juce::roundToInt (accG * 255.0f),
                                                                            (juce::uint8) juce::roundToInt (accB * 255.0f))));
                }
            }
            return img;
        }

        const juce::Image& body (int radiusPx)
        {
            static std::map<int, juce::Image> cache;
            auto& img = cache[radiusPx];
            if (! img.isValid())
                img = render (radiusPx);
            return img;
        }

        // Screen position of a point on the knob (knob radii, z up from the panel).
        inline juce::Point<float> project (juce::Point<float> c, float R, float x, float y, float z)
        {
            return { c.x + x * R, c.y - (y * sinE + z * cosE) * R };
        }

        inline bool hiddenByCap (float x, float y, float z)
        {
            for (int i = 1; i <= 24; ++i)
            {
                const float s = (float) i / 24.0f * (capH + 0.1f - z) / sinE;
                const float px = x, py = y - s * cosE, pz = z + s * sinE;
                if (pz < capHeight (std::sqrt (px * px + py * py)))
                    return true;
            }
            return false;
        }
    }

    void paintKnobBody (juce::Graphics& g, juce::Rectangle<float> area, float angle, float scaleFactor, float alpha)
    {
        juce::ignoreUnused (scaleFactor);
        const auto c = area.getCentre();
        const float R = area.getWidth() * 0.5f;
        constexpr float oversampling = 2.5f;
        const auto& img = Knob3D::body (juce::roundToInt (R * oversampling));
        const float half = Knob3D::extent * R;
        g.setOpacity (alpha);
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (img, juce::Rectangle<float> (2.0f * half, 2.0f * half).withCentre (c), juce::RectanglePlacement::stretchToFit);

        // Pointer: a white line printed on the top of the skirt, hidden where the cap is in front of it.
        const float dx = std::sin (angle), dy = std::cos (angle);
        juce::Path line;
        bool started = false;
        for (int i = 0; i <= 16; ++i)
        {
            const float rr = 0.71f + 0.19f * (float) i / 16.0f;
            const float z = Knob3D::skirtHeight (rr) + 0.004f;
            if (Knob3D::hiddenByCap (dx * rr, dy * rr, z)) { started = false; continue; }
            const auto pt = Knob3D::project (c, R, dx * rr, dy * rr, z);
            if (! started) { line.startNewSubPath (pt); started = true; }
            else line.lineTo (pt);
        }
        g.setColour (juce::Colour (0xfff4f2ec).withAlpha (alpha));
        g.strokePath (line, juce::PathStrokeType (juce::jmax (1.4f, R * 0.06f), juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
    }

    void paintScrew (juce::Graphics& g, juce::Point<float> c, float r, float angle)
    {
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillEllipse (juce::Rectangle<float> (r * 2.4f, r * 2.4f).withCentre (c.translated (0.6f, 1.2f)));
        paintTurnedMetal (g, juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c), 0.62f, 0.25f, 1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.drawEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c), 0.7f);
        // Cross-head recess.
        for (float a : { angle, angle + juce::MathConstants<float>::halfPi })
        {
            g.setColour (juce::Colour (0xff141416));
            g.drawLine (juce::Line<float> (polar (c, r * 0.62f, a), polar (c, r * 0.62f, a + juce::MathConstants<float>::pi)), r * 0.30f);
            g.setColour (juce::Colours::white.withAlpha (0.25f));
            g.drawLine (juce::Line<float> (polar (c, r * 0.62f, a).translated (0.0f, r * 0.18f),
                                           polar (c, r * 0.62f, a + juce::MathConstants<float>::pi).translated (0.0f, r * 0.18f)), 0.5f);
        }
    }

    namespace
    {
        // Fine grain for the black sub-panels (a tile, so it stays cheap to paint).
        const juce::Image& grainTile()
        {
            static juce::Image tile = []
            {
                juce::Image img (juce::Image::ARGB, 128, 128, true);
                std::mt19937 rng (11);
                std::uniform_real_distribution<float> u (0.0f, 1.0f);
                for (int y = 0; y < 128; ++y)
                    for (int x = 0; x < 128; ++x)
                    {
                        const float v = u (rng);
                        img.setPixelAt (x, y, (v > 0.5f ? juce::Colours::white : juce::Colours::black).withAlpha (0.045f * std::abs (v - 0.5f) * 2.0f));
                    }
                return img;
            }();
            return tile;
        }
    }

    void paintSection (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& title)
    {
        constexpr float corner = 9.0f;
        if (Theme::insetSections)
        {
            // A black sub-panel set into the frame: a bevelled metal lip, then the recessed face.
            g.setColour (juce::Colours::black.withAlpha (0.35f));
            g.fillRoundedRectangle (area.expanded (3.0f).translated (0.0f, 1.5f), corner + 3.0f);
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff9a9ca0), 0.0f, area.getY() - 2.5f,
                                                     juce::Colour (0xff36373a), 0.0f, area.getBottom() + 2.5f, false));
            g.fillRoundedRectangle (area.expanded (2.5f), corner + 2.5f);
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1d1e20), 0.0f, area.getY(),
                                                     juce::Colour (0xff111213), 0.0f, area.getBottom(), false));
            g.fillRoundedRectangle (area, corner);
            g.setTiledImageFill (grainTile(), 0, 0, 1.0f);
            g.fillRoundedRectangle (area, corner);
            {
                juce::Graphics::ScopedSaveState state (g);
                juce::Path clip;
                clip.addRoundedRectangle (area, corner);
                g.reduceClipRegion (clip);
                g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.60f), 0.0f, area.getY(),
                                                         juce::Colours::black.withAlpha (0.0f), 0.0f, area.getY() + 12.0f, false));
                g.fillRect (area.withHeight (12.0f));
                g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.35f), area.getX(), 0.0f,
                                                         juce::Colours::black.withAlpha (0.0f), area.getX() + 8.0f, 0.0f, false));
                g.fillRect (area.withWidth (8.0f));
            }
            g.setColour (juce::Colours::black.withAlpha (0.8f));
            g.drawRoundedRectangle (area, corner, 1.0f);
        }
        else
        {
            // Outlined section on the grey panel: a fine raised rule.
            g.setColour (juce::Colours::black.withAlpha (0.35f));
            g.drawRoundedRectangle (area.translated (0.0f, 1.3f), corner, 1.4f);
            g.setColour (juce::Colour (0xffb4b6ba).withAlpha (0.85f));
            g.drawRoundedRectangle (area, corner, 1.4f);
        }
        if (title.isNotEmpty())
        {
            g.setColour (Theme::legend);
            g.setFont (Theme::label (14.0f));
            g.drawText (title, area.withHeight (22.0f).translated (0.0f, 5.0f), juce::Justification::centred, false);
        }
    }

    void paintEar (juce::Graphics& g, juce::Rectangle<float> ear, bool leftSide)
    {
        paintFaceplate (g, ear);
        g.setColour (juce::Colours::black.withAlpha (0.30f));
        g.fillRect (ear);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.drawLine (leftSide ? ear.getRight() : ear.getX(), ear.getY(), leftSide ? ear.getRight() : ear.getX(), ear.getBottom(), 1.5f);
        for (float t : { 0.12f, 0.88f })
        {
            const auto slot = juce::Rectangle<float> (14.0f, 24.0f).withCentre ({ ear.getCentreX(), ear.getY() + ear.getHeight() * t });
            g.setColour (juce::Colour (0xff060607));
            g.fillRoundedRectangle (slot, 7.0f);
            g.setColour (juce::Colours::white.withAlpha (0.12f));
            g.drawRoundedRectangle (slot.translated (0.0f, 1.0f), 7.0f, 0.8f);
            paintScrew (g, slot.getCentre(), 6.5f, leftSide ? 0.6f : -0.4f);
        }
    }
}
