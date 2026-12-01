#include "ObsidianWidgets.h"

namespace
{
    constexpr float startAngle = juce::MathConstants<float>::pi * 1.2f;
    constexpr float endAngle = juce::MathConstants<float>::pi * 2.8f;

    void glowStroke (juce::Graphics& g, const juce::Path& p, juce::Colour c, float width)
    {
        // Soft glow: a few wide, faint strokes under the line itself.
        for (int i = 3; i >= 1; --i)
        {
            g.setColour (c.withAlpha (0.07f * (float) (4 - i)));
            g.strokePath (p, juce::PathStrokeType (width * (1.0f + 1.6f * (float) i), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setColour (c);
        g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
}

//==============================================================================
ObsidianKnob::ObsidianKnob (APVTS& state, const char* paramId, const juce::String& l, bool isBig)
    : juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox),
      label (l), big (isBig), attachment (state, paramId, *this)
{
    setRotaryParameters (startAngle, endAngle, true);
    setVelocityBasedMode (false);
    setMouseDragSensitivity (isBig ? 320 : 240);
    setDoubleClickReturnValue (true, state.getParameter (paramId)->convertFrom0to1 (state.getParameter (paramId)->getDefaultValue()));
    setPopupDisplayEnabled (false, false, nullptr);
}

juce::Rectangle<float> ObsidianKnob::knobArea() const
{
    auto r = getLocalBounds().toFloat();
    const float textH = big ? 70.0f : 50.0f;
    r.removeFromBottom (textH);
    const float d = juce::jmin (r.getWidth(), r.getHeight());
    return r.withSizeKeepingCentre (d, d);
}

void ObsidianKnob::resized() { juce::Slider::resized(); }

void ObsidianKnob::paint (juce::Graphics& g)
{
    const auto area = knobArea();
    const auto c = area.getCentre();
    const float R = area.getWidth() * 0.5f;
    const float pos = (float) valueToProportionOfLength (getValue());
    const float angle = startAngle + pos * (endAngle - startAngle);

    // Outer track and value arc
    const float arcR = R - (big ? 6.0f : 4.0f);
    const float arcW = big ? 7.0f : 4.0f;
    juce::Path track;
    track.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
    g.setColour (juce::Colours::black.withAlpha (0.65f));
    g.strokePath (track, juce::PathStrokeType (arcW + 2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (Theme::line.withAlpha (0.8f));
    g.strokePath (track, juce::PathStrokeType (arcW * 0.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    const float from = bipolar ? (startAngle + endAngle) * 0.5f : startAngle;
    if (std::abs (angle - from) > 0.002f)
    {
        juce::Path value;
        value.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, juce::jmin (from, angle), juce::jmax (from, angle), true);
        glowStroke (g, value, Theme::rose, arcW);
    }

    // Metal side (knurled ring)
    const float ringR = arcR - arcW * 1.6f - (big ? 6.0f : 3.0f);
    auto ring = juce::Rectangle<float> (ringR * 2.0f, ringR * 2.0f).withCentre (c);
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillEllipse (ring.translated (0.0f, ringR * 0.07f).expanded (ringR * 0.06f));
    g.setGradientFill (juce::ColourGradient (Theme::metal, c.x - ringR, c.y - ringR, Theme::metalDark, c.x + ringR, c.y + ringR, false));
    g.fillEllipse (ring);
    {
        const int teeth = big ? 72 : 48;
        g.setColour (juce::Colours::black.withAlpha (0.28f));
        for (int i = 0; i < teeth; ++i)
        {
            const float a = juce::MathConstants<float>::twoPi * (float) i / (float) teeth;
            const juce::Point<float> p1 (c.x + std::sin (a) * ringR * 0.93f, c.y - std::cos (a) * ringR * 0.93f);
            const juce::Point<float> p2 (c.x + std::sin (a) * ringR, c.y - std::cos (a) * ringR);
            g.drawLine ({ p1, p2 }, big ? 1.2f : 0.9f);
        }
    }

    // Glossy black cap
    const float capR = ringR * 0.88f;
    auto cap = juce::Rectangle<float> (capR * 2.0f, capR * 2.0f).withCentre (c);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3a40), c.x, cap.getY(), juce::Colour (0xff050506), c.x, cap.getBottom(), false));
    g.fillEllipse (cap);
    // specular highlight
    {
        juce::ColourGradient hl (juce::Colours::white.withAlpha (0.22f), c.x - capR * 0.35f, c.y - capR * 0.75f,
                                 juce::Colours::white.withAlpha (0.0f), c.x, c.y + capR * 0.1f, true);
        g.setGradientFill (hl);
        g.fillEllipse (cap.reduced (capR * 0.06f));
    }
    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.drawEllipse (cap.reduced (0.6f), 1.0f);
    if (big)
    {
        g.setColour (Theme::rose.withAlpha (0.55f));
        g.drawEllipse (ring.expanded (2.5f), 2.0f);
    }

    // Pointer
    const float pIn = capR * 0.45f, pOut = capR * 0.86f;
    const juce::Point<float> a (c.x + std::sin (angle) * pIn, c.y - std::cos (angle) * pIn);
    const juce::Point<float> b (c.x + std::sin (angle) * pOut, c.y - std::cos (angle) * pOut);
    juce::Path ptr;
    ptr.startNewSubPath (a);
    ptr.lineTo (b);
    glowStroke (g, ptr, Theme::roseLight, big ? 4.5f : 3.0f);

    // Label + value
    auto text = getLocalBounds().toFloat();
    text = text.removeFromBottom (big ? 70.0f : 50.0f);
    g.setColour (Theme::text);
    g.setFont (Theme::caps (big ? 20.0f : 14.5f, 0.22f));
    g.drawText (label.toUpperCase(), text.removeFromTop (big ? 34.0f : 24.0f), juce::Justification::centred);
    g.setColour (big ? Theme::rose : Theme::muted);
    g.setFont (Theme::mono (big ? 17.0f : 13.5f));
    g.drawText (getTextFromValue (getValue()), text, juce::Justification::centredTop);
}

//==============================================================================
void GlowButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (3.0f);
    const float corner = r.getHeight() * 0.5f;
    const bool on = getToggleState();

    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (r.translated (0.0f, 2.0f), corner);
    g.setGradientFill (juce::ColourGradient (juce::Colour (down ? 0xff141416 : 0xff2b2b30), r.getCentreX(), r.getY(),
                                             juce::Colour (0xff0d0d0f), r.getCentreX(), r.getBottom(), false));
    g.fillRoundedRectangle (r, corner);

    if (progress >= 0.0f)
    {
        auto fill = r.reduced (3.0f);
        fill.setWidth (fill.getWidth() * juce::jlimit (0.0f, 1.0f, progress));
        g.setColour (Theme::rose.withAlpha (0.35f));
        g.fillRoundedRectangle (fill, fill.getHeight() * 0.5f);
    }

    if (on || outlined)
    {
        juce::Path outline;
        outline.addRoundedRectangle (r.reduced (1.0f), corner);
        glowStroke (g, outline, on ? Theme::rose : Theme::rose.withAlpha (0.85f), outlined ? 3.0f : 1.6f);
    }
    else
    {
        g.setColour (juce::Colours::white.withAlpha (highlighted ? 0.18f : 0.09f));
        g.drawRoundedRectangle (r.reduced (0.5f), corner, 1.0f);
    }

    g.setColour (on ? Theme::text : (highlighted ? Theme::text : Theme::muted));
    g.setFont (Theme::caps (juce::jmin (15.0f, r.getHeight() * 0.32f), 0.18f));
    g.drawText ((caption.isNotEmpty() ? caption : getButtonText()).toUpperCase(), r, juce::Justification::centred);
}

//==============================================================================
SegmentedChoice::SegmentedChoice (APVTS& s, const char* paramId)
    : state (s), id (paramId),
      attachment (*s.getParameter (paramId), [this] (float) { repaint(); })
{
    if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (s.getParameter (paramId)))
        items = c->choices;
    attachment.sendInitialUpdate();
}

int SegmentedChoice::indexAt (juce::Point<float> p) const
{
    if (items.isEmpty()) return -1;
    return juce::jlimit (0, items.size() - 1, (int) (p.x / ((float) getWidth() / (float) items.size())));
}

void SegmentedChoice::mouseDown (const juce::MouseEvent& e)
{
    const int i = indexAt (e.position);
    if (i >= 0)
        attachment.setValueAsCompleteGesture ((float) i);
}

void SegmentedChoice::mouseMove (const juce::MouseEvent& e)
{
    const int i = indexAt (e.position);
    if (i != hover) { hover = i; repaint(); }
}

void SegmentedChoice::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (2.0f);
    const float corner = r.getHeight() * 0.5f;
    drawRecessedGlass (g, r, corner);

    const int current = juce::roundToInt (rba::currentValue (state, id));
    const float w = r.getWidth() / (float) juce::jmax (1, items.size());
    for (int i = 0; i < items.size(); ++i)
    {
        auto cell = juce::Rectangle<float> (r.getX() + w * (float) i, r.getY(), w, r.getHeight()).reduced (5.0f);
        if (i == current)
        {
            g.setColour (juce::Colours::black.withAlpha (0.6f));
            g.fillRoundedRectangle (cell.translated (0.0f, 2.0f), cell.getHeight() * 0.5f);
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff35353a), cell.getCentreX(), cell.getY(),
                                                     juce::Colour (0xff121214), cell.getCentreX(), cell.getBottom(), false));
            g.fillRoundedRectangle (cell, cell.getHeight() * 0.5f);
            g.setColour (Theme::rose.withAlpha (0.5f));
            g.drawRoundedRectangle (cell, cell.getHeight() * 0.5f, 1.2f);
        }
        g.setColour (i == current ? Theme::text : (i == hover ? Theme::muted.brighter (0.3f) : Theme::faint.brighter (0.25f)));
        g.setFont (Theme::caps (15.5f, 0.18f));
        g.drawText (items[i].toUpperCase(), cell, juce::Justification::centred);
    }
}

//==============================================================================
void drawRecessedGlass (juce::Graphics& g, juce::Rectangle<float> r, float corner)
{
    g.setColour (juce::Colours::black.withAlpha (0.75f));
    g.fillRoundedRectangle (r, corner);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff060607), r.getCentreX(), r.getY(),
                                             juce::Colour (0xff121215), r.getCentreX(), r.getBottom(), false));
    g.fillRoundedRectangle (r.reduced (1.5f), corner);
    // inner shadow on top, light edge at the bottom
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.7f), r.getCentreX(), r.getY(),
                                             juce::Colours::transparentBlack, r.getCentreX(), r.getY() + juce::jmin (18.0f, r.getHeight() * 0.3f), false));
    g.fillRoundedRectangle (r.reduced (1.5f), corner);
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.drawRoundedRectangle (r.reduced (0.5f), corner, 1.0f);
}

void drawObsidianPanel (juce::Graphics& g, juce::Rectangle<float> body)
{
    const float corner = 22.0f;
    g.setColour (juce::Colours::black);
    g.fillRoundedRectangle (body.expanded (2.0f), corner + 2.0f);
    g.setGradientFill (juce::ColourGradient (Theme::glassTop, body.getX(), body.getY(), Theme::glassBottom, body.getX(), body.getBottom(), false));
    g.fillRoundedRectangle (body, corner);

    // Glass reflections: a soft top-left sheen and a diagonal streak.
    {
        juce::ColourGradient sheen (juce::Colours::white.withAlpha (0.13f), body.getX() + body.getWidth() * 0.15f, body.getY(),
                                    juce::Colours::white.withAlpha (0.0f), body.getX() + body.getWidth() * 0.15f, body.getY() + body.getHeight() * 0.35f, true);
        g.setGradientFill (sheen);
        g.fillRoundedRectangle (body, corner);

        juce::Path streak;
        const float x0 = body.getX() + body.getWidth() * 0.62f;
        streak.startNewSubPath (x0, body.getY());
        streak.lineTo (x0 + body.getWidth() * 0.1f, body.getY());
        streak.lineTo (x0 - body.getWidth() * 0.12f, body.getBottom());
        streak.lineTo (x0 - body.getWidth() * 0.2f, body.getBottom());
        streak.closeSubPath();
        g.saveState();
        g.reduceClipRegion (streak);
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.045f), x0, body.getY(),
                                                 juce::Colours::white.withAlpha (0.0f), x0 - body.getWidth() * 0.1f, body.getBottom(), false));
        g.fillRoundedRectangle (body, corner);
        g.restoreState();
    }
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.drawRoundedRectangle (body.reduced (0.75f), corner, 1.5f);
}

void drawRackSide (juce::Graphics& g, juce::Rectangle<float> side, bool left)
{
    // Brushed metal rack ear with two screws and a vertical handle.
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff8d8d94), side.getX(), side.getY(),
                                             juce::Colour (0xff3e3e44), side.getRight(), side.getBottom(), false));
    g.fillRoundedRectangle (side, 8.0f);
    {
        juce::Random rng (left ? 7 : 11);
        for (int i = 0; i < 160; ++i)
        {
            const float y = side.getY() + rng.nextFloat() * side.getHeight();
            g.setColour (juce::Colours::white.withAlpha (0.015f + 0.03f * rng.nextFloat()));
            g.drawHorizontalLine ((int) y, side.getX() + 2.0f, side.getRight() - 2.0f);
        }
    }
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawRoundedRectangle (side.reduced (0.5f), 8.0f, 1.0f);

    auto screw = [&] (juce::Point<float> c)
    {
        const float r = 9.0f;
        auto s = juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c);
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillEllipse (s.expanded (2.0f).translated (0.0f, 1.5f));
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffe2e2e6), s.getX(), s.getY(), juce::Colour (0xff55555b), s.getRight(), s.getBottom(), false));
        g.fillEllipse (s);
        g.setColour (juce::Colours::black.withAlpha (0.7f));
        const float a = left ? 0.6f : 2.1f;
        g.drawLine (c.x - std::cos (a) * r * 0.7f, c.y - std::sin (a) * r * 0.7f, c.x + std::cos (a) * r * 0.7f, c.y + std::sin (a) * r * 0.7f, 2.4f);
        g.drawLine (c.x - std::sin (a) * r * 0.7f, c.y + std::cos (a) * r * 0.7f, c.x + std::sin (a) * r * 0.7f, c.y - std::cos (a) * r * 0.7f, 2.4f);
    };
    const float cx = side.getCentreX();
    screw ({ cx, side.getY() + 34.0f });
    screw ({ cx, side.getBottom() - 34.0f });

    // Handle: a polished bar standing off the ear on two posts.
    const float top = side.getY() + side.getHeight() * 0.24f, bottom = side.getBottom() - side.getHeight() * 0.24f;
    auto bar = juce::Rectangle<float> (cx - 7.0f, top, 14.0f, bottom - top);
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillRoundedRectangle (bar.translated (left ? 4.0f : -4.0f, 4.0f).expanded (2.0f), 7.0f);
    for (float y : { top + 8.0f, bottom - 8.0f })
    {
        auto post = juce::Rectangle<float> (18.0f, 14.0f).withCentre ({ cx, y });
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff6c6c72), post.getX(), post.getY(), juce::Colour (0xff2a2a2e), post.getRight(), post.getBottom(), false));
        g.fillRoundedRectangle (post, 4.0f);
    }
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff1f1f4), bar.getX(), bar.getY(), juce::Colour (0xff6e6e75), bar.getRight(), bar.getY(), false));
    g.fillRoundedRectangle (bar, 7.0f);
    g.setColour (juce::Colours::white.withAlpha (0.55f));
    g.fillRoundedRectangle (bar.withWidth (3.0f).translated (3.0f, 6.0f).withTrimmedBottom (12.0f), 1.5f);
}
