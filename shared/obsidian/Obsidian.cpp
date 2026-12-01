#include "Obsidian.h"
#include <BinaryData.h>

namespace Obsidian
{
    namespace
    {
        juce::Typeface::Ptr typeface (const char* data, int size)
        {
            return juce::Typeface::createSystemTypefaceFor (data, (size_t) size);
        }
        juce::Typeface::Ptr displayFace() { static auto t = typeface (BinaryData::InterDisplayLight_otf, BinaryData::InterDisplayLight_otfSize); return t; }
        juce::Typeface::Ptr semiFace()    { static auto t = typeface (BinaryData::InterSemiBold_otf, BinaryData::InterSemiBold_otfSize); return t; }
        juce::Typeface::Ptr mediumFace()  { static auto t = typeface (BinaryData::InterMedium_otf, BinaryData::InterMedium_otfSize); return t; }
        juce::Typeface::Ptr monoFace()    { static auto t = typeface (BinaryData::JetBrainsMonoRegular_ttf, BinaryData::JetBrainsMonoRegular_ttfSize); return t; }

        juce::Font make (juce::Typeface::Ptr t, float h) { return juce::Font (juce::FontOptions (t).withHeight (h)); }

        constexpr float startAngle = juce::MathConstants<float>::pi * -0.75f;
        constexpr float endAngle = juce::MathConstants<float>::pi * 0.75f;
    }

    juce::Font display (float h) { return make (displayFace(), h); }
    juce::Font semi (float h)    { return make (semiFace(), h); }
    juce::Font medium (float h)  { return make (mediumFace(), h); }
    juce::Font mono (float h)    { return make (monoFace(), h); }
    juce::Font caps (float h, float tracking) { return semi (h).withExtraKerningFactor (tracking); }

    juce::Image image (const char* name)
    {
        static std::map<juce::String, juce::Image> cache;
        auto it = cache.find (name);
        if (it != cache.end())
            return it->second;
        int size = 0;
        const char* data = BinaryData::getNamedResource (name, size);
        auto img = data != nullptr ? juce::ImageCache::getFromMemory (data, size) : juce::Image();
        cache[name] = img;
        return img;
    }

    void drawTracked (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area, juce::Font font, float trackingEm,
                      juce::Justification just)
    {
        g.setFont (font.withExtraKerningFactor (trackingEm));
        g.drawText (text, area, just, false);
    }

    void strokeGlow (juce::Graphics& g, const juce::Path& p, juce::Colour c, float width, float glowRadius)
    {
        for (int i = 4; i >= 1; --i)
        {
            const float t = (float) i / 4.0f;
            g.setColour (c.withAlpha (0.10f * (1.0f - t) + 0.035f));
            g.strokePath (p, juce::PathStrokeType (width + glowRadius * t * 2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setColour (c);
        g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    //==========================================================================
    class Knob::Invisible : public juce::LookAndFeel_V4
    {
    public:
        void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override {}
    };

    Knob::Knob (APVTS& s, const juce::String& paramId, const juce::String& l, Size sz)
        : invisible (std::make_unique<Invisible>()), state (s), id (paramId), label (l), size (sz)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setRotaryParameters (startAngle + juce::MathConstants<float>::twoPi, endAngle + juce::MathConstants<float>::twoPi, true);
        slider.setLookAndFeel (invisible.get());
        slider.setMouseDragSensitivity (size == Size::big ? 320 : 220);
        slider.setVelocityModeParameters (1.0, 1, 0.0, false, juce::ModifierKeys::shiftModifier);
        slider.onValueChange = [this] { repaint(); };
        addAndMakeVisible (slider);
        attachment = std::make_unique<APVTS::SliderAttachment> (state, id, slider);
        if (auto* p = state.getParameter (id))
            slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
    }

    Knob::~Knob()
    {
        attachment.reset();
        slider.setLookAndFeel (nullptr);
    }

    float Knob::diameter() const
    {
        return size == Size::big ? 176.0f : (size == Size::small ? 70.0f : 50.0f);
    }

    juce::Rectangle<float> Knob::dialBounds() const
    {
        const float d = diameter();
        const float top = size == Size::big ? 28.0f : 12.0f;
        return { (float) getWidth() * 0.5f - d * 0.5f, top, d, d };
    }

    void Knob::resized()
    {
        slider.setBounds (dialBounds().expanded (size == Size::big ? 26.0f : 10.0f).toNearestInt());
    }

    void Knob::paint (juce::Graphics& g)
    {
        const auto dial = dialBounds();
        const auto c = dial.getCentre();
        const float r = dial.getWidth() * 0.5f;
        auto* p = state.getParameter (id);
        const float v = p != nullptr ? p->getValue() : 0.0f;
        const float angle = startAngle + v * (endAngle - startAngle);
        const bool enabled = isEnabled();

        // Value arc around the knob (track + rose value).
        const float arcR = r + (size == Size::big ? 22.0f : 8.0f);
        const float arcW = size == Size::big ? 4.0f : 2.2f;
        juce::Path track;
        track.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
        g.setColour (juce::Colour (0xff1c1d22));
        g.strokePath (track, juce::PathStrokeType (arcW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        if (v > 0.002f)
        {
            juce::Path value;
            value.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, angle, true);
            const auto col = enabled ? Colours::accent : Colours::faint;
            strokeGlow (g, value, col, arcW, size == Size::big ? 9.0f : 4.0f);
        }

        // Knob body (3D render with its own shadow).
        const char* sprite = size == Size::big ? "knob_big_png" : (size == Size::small ? "knob_small_png" : "knob_mini_png");
        auto img = image (sprite);
        if (img.isValid())
        {
            const auto area = dial.withSizeKeepingCentre (dial.getWidth() * 1.5f, dial.getHeight() * 1.5f);
            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            g.setOpacity (enabled ? 1.0f : 0.55f);
            g.drawImage (img, area, juce::RectanglePlacement::stretchToFit);
            g.setOpacity (1.0f);
        }
        else
        {
            g.setColour (juce::Colour (0xff101114));
            g.fillEllipse (dial);
            g.setColour (juce::Colour (0xff3a3d45));
            g.drawEllipse (dial, 1.5f);
        }

        // Pointer: a short rose line on the cap.
        {
            const float r0 = r * 0.52f, r1 = r * 0.84f;
            const auto a = juce::Point<float> (c.x + r0 * std::sin (angle), c.y - r0 * std::cos (angle));
            const auto b = juce::Point<float> (c.x + r1 * std::sin (angle), c.y - r1 * std::cos (angle));
            juce::Path ptr;
            ptr.startNewSubPath (a);
            ptr.lineTo (b);
            strokeGlow (g, ptr, enabled ? Colours::accent : Colours::faint, size == Size::big ? 4.0f : 2.4f, size == Size::big ? 6.0f : 3.0f);
        }

        // Label and value.
        auto text = getLocalBounds().toFloat().withTop (dial.getBottom() + (size == Size::big ? 30.0f : 12.0f));
        const float labelH = size == Size::big ? 16.0f : (size == Size::small ? 12.0f : 11.0f);
        g.setColour (enabled ? Colours::text : Colours::faint);
        drawTracked (g, label.toUpperCase(), text.removeFromTop (labelH + 4.0f), semi (labelH), 0.16f, juce::Justification::centred);
        juce::String valueText;
        if (formatter && p != nullptr)
            valueText = formatter (p->convertFrom0to1 (v));
        else if (p != nullptr)
            valueText = p->getText (v, 32);
        g.setColour (size == Size::big ? Colours::accent : Colours::muted);
        g.setFont (mono (size == Size::big ? 15.0f : 12.0f));
        g.drawText (valueText, text.removeFromTop (size == Size::big ? 22.0f : 16.0f), juce::Justification::centred, false);
        if (caption.isNotEmpty())
        {
            g.setColour (Colours::faint);
            g.setFont (medium (11.0f));
            g.drawText (caption, text.removeFromTop (16.0f), juce::Justification::centred, false);
        }
    }

    //==========================================================================
    void Pill::paintButton (juce::Graphics& g, bool highlighted, bool down)
    {
        auto b = getLocalBounds().toFloat().reduced (2.0f);
        const float rad = b.getHeight() * 0.5f;
        const bool on = getToggleState() || alwaysLit;

        g.setGradientFill (juce::ColourGradient (juce::Colour (down ? 0xff0c0d10 : 0xff1a1b20), b.getX(), b.getY(),
                                                 juce::Colour (0xff09090c), b.getX(), b.getBottom(), false));
        g.fillRoundedRectangle (b, rad);
        g.setColour (juce::Colours::white.withAlpha (highlighted ? 0.16f : 0.09f));
        g.drawRoundedRectangle (b.reduced (0.5f), rad, 1.0f);
        // top sheen
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.08f), b.getX(), b.getY(),
                                                 juce::Colours::transparentWhite, b.getX(), b.getCentreY(), false));
        g.fillRoundedRectangle (b.withHeight (b.getHeight() * 0.5f), rad);

        if (on)
        {
            juce::Path ring;
            ring.addRoundedRectangle (b.expanded (1.5f), rad + 1.5f);
            strokeGlow (g, ring, Colours::accent, 1.6f, 6.0f);
        }
        if (progress >= 0.0f)
        {
            auto bar = b.reduced (rad * 0.6f, 0.0f).withTop (b.getBottom() - 4.0f).withHeight (2.0f);
            g.setColour (Colours::accentDeep);
            g.fillRoundedRectangle (bar, 1.0f);
            g.setColour (Colours::accent);
            g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, progress)), 1.0f);
        }
        g.setColour (on ? juce::Colours::white : (isEnabled() ? Colours::text : Colours::faint));
        drawTracked (g, getButtonText().toUpperCase(), b, semi (juce::jmin (13.0f, b.getHeight() * 0.36f)), 0.14f, juce::Justification::centred);
    }

    //==========================================================================
    Segments::Segments (APVTS& s, const juce::String& paramId, juce::StringArray l)
        : labels (std::move (l)),
          attachment (*s.getParameter (paramId), [this] (float v)
          {
              current = juce::jlimit (0, labels.size() - 1, juce::roundToInt (v));
              repaint();
              if (onChange) onChange (current);
          }, nullptr)
    {
        attachment.sendInitialUpdate();
    }

    void Segments::paint (juce::Graphics& g)
    {
        auto b = getLocalBounds().toFloat().reduced (1.0f);
        const float rad = b.getHeight() * 0.5f;
        g.setColour (Colours::well);
        g.fillRoundedRectangle (b, rad);
        g.setColour (juce::Colours::black.withAlpha (0.7f));
        g.drawRoundedRectangle (b.translated (0.0f, 1.0f), rad, 1.5f);
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.drawRoundedRectangle (b, rad, 1.0f);

        const float w = b.getWidth() / (float) labels.size();
        for (int i = 0; i < labels.size(); ++i)
        {
            auto seg = juce::Rectangle<float> (b.getX() + w * (float) i, b.getY(), w, b.getHeight());
            if (i == current)
            {
                auto pill = seg.reduced (4.0f);
                g.setGradientFill (juce::ColourGradient (juce::Colour (0xff22232a), pill.getX(), pill.getY(),
                                                         juce::Colour (0xff0e0f12), pill.getX(), pill.getBottom(), false));
                g.fillRoundedRectangle (pill, pill.getHeight() * 0.5f);
                juce::Path ring;
                ring.addRoundedRectangle (pill, pill.getHeight() * 0.5f);
                strokeGlow (g, ring, Colours::accent.withAlpha (0.85f), 1.2f, 4.0f);
            }
            g.setColour (i == current ? juce::Colours::white : Colours::muted);
            drawTracked (g, labels[i].toUpperCase(), seg, semi (juce::jmin (13.0f, b.getHeight() * 0.32f)), 0.16f, juce::Justification::centred);
        }
    }

    void Segments::mouseDown (const juce::MouseEvent& e)
    {
        const int i = juce::jlimit (0, labels.size() - 1, (int) (e.position.x / ((float) getWidth() / (float) labels.size())));
        attachment.setValueAsCompleteGesture ((float) i);
    }

    void brandMark (juce::Graphics& g, juce::Rectangle<float> area)
    {
        // Concept C "Three Arcs" (the 512-unit master in brand/logo/rbac-mark.svg).
        const auto u = area.getWidth() / 512.0f;
        const auto corner = 118.0f * u;
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2a63e0), area.getCentreX(), area.getY(),
                                                 juce::Colour (0xff11287a), area.getCentreX(), area.getBottom(), false));
        g.fillRoundedRectangle (area, corner);
        struct Arc { float radius, sweep; juce::Colour colour; };
        const Arc arcs[] = { { 178.0f, 839.0f / 178.0f, juce::Colours::white },
                             { 124.0f, 545.0f / 124.0f, juce::Colour (0xff8ddcff) },
                             {  70.0f, 290.0f /  70.0f, juce::Colour (0xff6f9cff) } };
        const auto c = area.getCentre();
        const auto start = juce::MathConstants<float>::pi * 1.25f;
        for (const auto& arc : arcs)
        {
            juce::Path p;
            p.addCentredArc (c.x, c.y, arc.radius * u, arc.radius * u, 0.0f, start, start + arc.sweep, true);
            g.setColour (arc.colour);
            g.strokePath (p, juce::PathStrokeType (28.0f * u, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setColour (juce::Colours::white);
        g.fillEllipse (juce::Rectangle<float> (44.0f * u, 44.0f * u).withCentre (c));
    }

    //==========================================================================
    void paintBrandHeader (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& product, const juce::String& descriptor)
    {
        // Product name, wide and light, with the descriptor beside it.
        auto row = area;
        g.setColour (Colours::text);
        const auto nameFont = display (34.0f).withExtraKerningFactor (0.30f);
        g.setFont (nameFont);
        const float nameW = juce::GlyphArrangement::getStringWidth (nameFont, product) + 8.0f;
        auto nameArea = row.removeFromLeft (nameW).withTrimmedBottom (row.getHeight() * 0.36f);
        g.drawText (product, nameArea, juce::Justification::bottomLeft, false);
        g.setColour (Colours::accent);
        const float descW = juce::GlyphArrangement::getStringWidth (semi (12.0f).withExtraKerningFactor (0.24f), descriptor.toUpperCase()) + 12.0f;
        drawTracked (g, descriptor.toUpperCase(), juce::Rectangle<float> (nameArea.getRight() + 10.0f, nameArea.getY(), juce::jmax (220.0f, descW), nameArea.getHeight() - 5.0f),
                     semi (12.0f), 0.24f, juce::Justification::bottomLeft);

        // Brand: mark + RAZ BURG AUDIOCRAFTS under the name.
        auto brand = juce::Rectangle<float> (area.getX() + 1.0f, nameArea.getBottom() + 6.0f, 320.0f, 18.0f);
        brandMark (g, brand.removeFromLeft (18.0f));
        brand.removeFromLeft (8.0f);
        g.setColour (Colours::muted);
        drawTracked (g, "RAZ BURG AUDIOCRAFTS", brand, semi (10.5f), 0.26f, juce::Justification::centredLeft);
    }

    void paintSeriesBadge (juce::Graphics& g, juce::Rectangle<float> area)
    {
        g.setColour (Colours::faint);
        drawTracked (g, "SURGICAL PARTNER PACK", area, semi (10.0f), 0.34f, juce::Justification::centred);
        const float w = juce::GlyphArrangement::getStringWidth (semi (10.0f).withExtraKerningFactor (0.34f), "SURGICAL PARTNER PACK");
        g.setColour (Colours::line);
        const float y = area.getCentreY();
        g.drawLine (area.getCentreX() - w * 0.5f - 46.0f, y, area.getCentreX() - w * 0.5f - 12.0f, y, 1.0f);
        g.drawLine (area.getCentreX() + w * 0.5f + 12.0f, y, area.getCentreX() + w * 0.5f + 46.0f, y, 1.0f);
    }
}
