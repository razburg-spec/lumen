#include "RackWidgets.h"
#include <random>
#include <BinaryData.h>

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
        if (! compact)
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

    Rack::paintKnobBody (g, area, angle, size == Size::small ? 0.7f : (size == Size::large ? 1.3f : 1.0f), alpha);
    if (dimmed)
    {
        // Clearly out of action: the knob sinks into the panel (its section is off or the mode ignores it).
        g.setColour (Theme::bg.withAlpha (0.62f));
        g.fillEllipse (area.expanded (R * 0.06f));
    }



    // Title, or the value while the knob is touched.
    const bool showValue = slider.isMouseButtonDown() || (isMouseOverOrDragging (true) && ! dimmed);
    auto titleArea = juce::Rectangle<float> (0.0f, area.getBottom() + (compact ? R * 0.22f : R * 0.30f + labelSize * 0.6f), (float) getWidth(), 16.0f);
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
        const auto font = Theme::label (size == Size::small ? 11.5f : 13.0f);
        g.setFont (font);
        const auto oneLine = dimmed && dimCaption.isNotEmpty() ? title + "  " + dimCaption : title;
        if (oneLine == title || juce::GlyphArrangement::getStringWidth (font, oneLine) <= (float) getWidth() - 4.0f)
        {
            g.drawText (oneLine, titleArea, juce::Justification::centred, false);
        }
        else if (titleArea.getBottom() + 13.0f <= (float) getHeight())
        {
            // Too wide for one line: the caption goes underneath, a little smaller, never cut off.
            g.drawText (title, titleArea, juce::Justification::centred, false);
            g.setFont (Theme::label (size == Size::small ? 10.0f : 11.0f));
            g.drawText (dimCaption, titleArea.translated (0.0f, 13.0f), juce::Justification::centred, false);
        }
        else
        {
            g.drawFittedText (oneLine, titleArea.toNearestInt(), juce::Justification::centred, 1, 0.6f);
        }
    }
}

namespace
{
    // Handwritten maker's signature on the meter face (Great Vibes, SIL Open Font License).
    juce::Font signatureFont (float height)
    {
        static auto typeface = juce::Typeface::createSystemTypefaceFor (BinaryData::GreatVibesRegular_ttf, BinaryData::GreatVibesRegular_ttfSize);
        return juce::Font (juce::FontOptions (typeface).withHeight (height));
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

    // The bezel and chrome ring are part of the rendered panel; only the backlit face is drawn here.
    auto face = bounds.reduced (6.5f);
    g.setColour (Theme::vuFaceEdge.darker (0.25f));
    g.fillRoundedRectangle (face, 3.0f);
    // Lamps sit behind the bottom of the face: a warm hot spot that falls off towards the corners.
    g.setGradientFill (juce::ColourGradient (Theme::vuFace.brighter (0.12f), face.getCentreX(), face.getBottom() - face.getHeight() * 0.18f,
                                             Theme::vuFaceEdge.darker (0.05f), face.getX() - face.getWidth() * 0.05f, face.getY(), true));
    g.fillRoundedRectangle (face, 3.0f);

    // Scale arc.
    // The arc, its tick labels and the needle must stay inside the window on any face shape:
    // the radius follows the height, but never so wide that the ends of the scale leave the glass.
    const float sweepEnd = std::abs (valueToAngle (scale == Scale::gainReduction ? 20.0f : -1.0f));
    const float labelReach = 15.0f + 12.0f;   // label distance outside the arc plus half a label
    const float fitWidth = (face.getWidth() * 0.5f - 6.0f) / std::sin (sweepEnd) - labelReach;
    const float radius = juce::jmax (20.0f, juce::jmin (face.getHeight() * 0.92f, fitWidth));
    // Top of the arc stays where it was designed (38 % down the face).
    const juce::Point<float> pivot { face.getCentreX(), face.getY() + face.getHeight() * 0.38f + radius };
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

    // Maker's signature, written by hand on the face.
    if (scale == Scale::gainReduction)
    {
        g.setColour (Theme::vuInk.withAlpha (0.78f));
        g.setFont (signatureFont (juce::jlimit (8.0f, 26.0f, face.getHeight() * 0.115f)));
        g.drawText ("Raz Burg AudioCrafts", face.withTrimmedTop (face.getHeight() * 0.035f).withHeight (face.getHeight() * 0.15f),
                    juce::Justification::centred, false);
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
    const auto key = b.withSizeKeepingCentre (24.0f, 22.0f).withY (b.getY() + 18.0f);
    const bool on = getToggleState();
    const float alpha = isEnabled() ? 1.0f : 0.4f;

    // Round domed lamp above the key.
    const auto lamp = juce::Rectangle<float> (7.0f, 7.0f).withCentre ({ key.getCentreX(), b.getY() + 8.0f });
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

    // Rendered square key (up or pressed), 40 px square around the key.
    {
        static const juce::Image upImg = juce::ImageCache::getFromMemory (BinaryData::key_up_png, BinaryData::key_up_pngSize);
        static const juce::Image downImg = juce::ImageCache::getFromMemory (BinaryData::key_down_png, BinaryData::key_down_pngSize);
        g.setOpacity (alpha);
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage ((down || on) ? downImg : upImg, juce::Rectangle<float> (40.0f, 40.0f).withCentre (key.getCentre()), juce::RectanglePlacement::stretchToFit);
        if (highlighted)
        {
            g.setColour (juce::Colours::white.withAlpha (0.06f));
            g.fillRoundedRectangle (key, 3.0f);
        }
    }

    // On: the key face glows amber and the legend turns amber, so the state reads at a glance.
    if (on)
    {
        g.setColour (Theme::amber.withAlpha (0.28f * alpha));
        g.fillRoundedRectangle (key.reduced (2.0f), 3.0f);
        g.setColour (Theme::amber.withAlpha (0.75f * alpha));
        g.drawRoundedRectangle (key.reduced (2.0f), 3.0f, 1.2f);
    }
    g.setColour ((on ? Theme::amberInk : Theme::legend).withAlpha (alpha));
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

    g.setFont (Theme::label (10.5f));
    g.setColour (isUp ? Theme::amberInk : Theme::scale);
    g.drawText (up, upArea.withY (c.y - 32.0f), juce::Justification::centred, false);
    g.setColour (! isUp ? Theme::amberInk : Theme::scale);
    g.drawText (down, downArea, juce::Justification::centred, false);

    // Rendered nut and lever (tools/render3d/sprites.py), 64 px square around the pivot.
    {
        static const juce::Image upImg = juce::ImageCache::getFromMemory (BinaryData::toggle_up_png, BinaryData::toggle_up_pngSize);
        static const juce::Image downImg = juce::ImageCache::getFromMemory (BinaryData::toggle_down_png, BinaryData::toggle_down_pngSize);
        g.setOpacity (highlighted ? 1.0f : 0.97f);
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (isUp ? upImg : downImg, juce::Rectangle<float> (92.0f, 92.0f).withCentre (c), juce::RectanglePlacement::stretchToFit);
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


        void softShadow (juce::Graphics& g, juce::Rectangle<float> disc, float lift, float alpha)
        {
            for (int i = 6; i >= 1; --i)
            {
                const float t = (float) i / 6.0f;
                g.setColour (juce::Colours::black.withAlpha (alpha * 0.09f * (1.2f - t)));
                g.fillEllipse (disc.expanded (lift * 1.6f * t).translated (lift * 0.7f, lift * 1.4f));
            }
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

    // Rendered knob (Blender, see tools/render3d): chrome cap with a knurled rim on a black skirt,
    // with its own shadow. The pointer lines are drawn on top.
    const juce::Image& knobImage (float diameter)
    {
        static const juce::Image large  = juce::ImageCache::getFromMemory (BinaryData::knob96_png, BinaryData::knob96_pngSize);
        static const juce::Image medium = juce::ImageCache::getFromMemory (BinaryData::knob66_png, BinaryData::knob66_pngSize);
        static const juce::Image small  = juce::ImageCache::getFromMemory (BinaryData::knob46_png, BinaryData::knob46_pngSize);
        return diameter > 80.0f ? large : (diameter > 56.0f ? medium : small);
    }

    void paintKnobBody (juce::Graphics& g, juce::Rectangle<float> area, float angle, float scaleFactor, float alpha)
    {
        const auto c = area.getCentre();
        const float R = area.getWidth() * 0.5f;
        g.setOpacity (alpha);
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (knobImage (area.getWidth()), juce::Rectangle<float> (R * 3.0f, R * 3.0f).withCentre (c), juce::RectanglePlacement::stretchToFit);

        auto pointer = [&] (float from, float to, juce::Colour colour, float width)
        {
            g.setColour (colour.withAlpha (alpha));
            g.drawLine (juce::Line<float> (polar (c, from, angle), polar (c, to, angle)), width);
        };
        pointer (R * 0.72f, R * 0.93f, juce::Colour (0xfff2f1ec), 2.0f * scaleFactor);
        pointer (R * 0.10f, R * 0.46f, juce::Colour (0xff1a1a1c).withAlpha (0.85f), 1.8f * scaleFactor);
    }

    juce::Font seriesFont (float height)
    {
        static auto typeface = juce::Typeface::createSystemTypefaceFor (BinaryData::MichromaRegular_ttf, BinaryData::MichromaRegular_ttfSize);
        return juce::Font (juce::FontOptions (typeface).withHeight (height));
    }

    const juce::Image& stripImage()
    {
        static const juce::Image img = juce::ImageCache::getFromMemory (BinaryData::strip_jpg, BinaryData::strip_jpgSize);
        return img;
    }

    const juce::Image& panelImage()
    {
        static const juce::Image img = juce::ImageCache::getFromMemory (BinaryData::panel_jpg, BinaryData::panel_jpgSize);
        return img;
    }

    void paintSectionTitle (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& title)
    {
        g.setColour (Theme::legend);
        g.setFont (Theme::label (14.0f));
        g.drawText (title, area.withHeight (22.0f).translated (0.0f, 5.0f), juce::Justification::centred, false);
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
