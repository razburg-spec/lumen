#include "Obsidian.h"
#include <BinaryData.h>
#include <map>
#include <tuple>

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

        // Text is set larger than the nominal size: the series' 1280 px design opens at about 62% of the
        // screen, where the nominal sizes read small and soft next to the other plug-ins (Raz 2026-12-07).
        constexpr float textScale = 1.2f;
        juce::Font make (juce::Typeface::Ptr t, float h) { return juce::Font (juce::FontOptions (t).withHeight (h * textScale)); }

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

    namespace
    {
        // High-quality reduction: halve (2x2 box average) while the source is more than twice the target,
        // then one high-quality resample to the exact size.
        juce::Image reduceTo (const juce::Image& src, int w, int h)
        {
            juce::Image cur = src.convertedToFormat (juce::Image::ARGB);
            while (cur.getWidth() >= 2 * w && cur.getHeight() >= 2 * h)
            {
                const int nw = cur.getWidth() / 2, nh = cur.getHeight() / 2;
                juce::Image half (juce::Image::ARGB, nw, nh, false);
                const juce::Image::BitmapData s (cur, juce::Image::BitmapData::readOnly);
                juce::Image::BitmapData d (half, juce::Image::BitmapData::writeOnly);
                for (int y = 0; y < nh; ++y)
                {
                    const auto* r0 = s.getLinePointer (2 * y);
                    const auto* r1 = s.getLinePointer (2 * y + 1);
                    auto* o = d.getLinePointer (y);
                    for (int x = 0; x < nw; ++x)
                        for (int c = 0; c < 4; ++c)
                        {
                            const int a = 8 * x + c;
                            o[4 * x + c] = (juce::uint8) ((r0[a] + r0[a + 4] + r1[a] + r1[a + 4] + 2) >> 2);
                        }
                }
                cur = half;
            }
            if (cur.getWidth() == w && cur.getHeight() == h)
                return cur;
            juce::Image out (juce::Image::ARGB, w, h, true);
            juce::Graphics g (out);
            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            g.drawImage (cur, juce::Rectangle<float> ((float) w, (float) h), juce::RectanglePlacement::stretchToFit);
            return out;
        }
    }

    void drawSharp (juce::Graphics& g, const char* name, juce::Rectangle<float> area, float opacity)
    {
        auto src = image (name);
        if (! src.isValid() || area.isEmpty())
            return;
        // Physical pixels per design unit right here (window scale x Retina / Windows display scale).
        const float px = juce::jmax (0.1f, g.getInternalContext().getPhysicalPixelScaleFactor());
        const int w = juce::jlimit (1, 16384, juce::roundToInt (area.getWidth() * px));
        const int h = juce::jlimit (1, 16384, juce::roundToInt (area.getHeight() * px));

        struct Entry { juce::Image img; juce::uint32 used; };
        static std::map<std::tuple<juce::String, int, int>, Entry> cache;
        const auto key = std::make_tuple (juce::String (name), w, h);
        auto it = cache.find (key);
        if (it == cache.end())
        {
            if (cache.size() > 24)   // a window resize leaves old sizes behind: drop the oldest
            {
                auto oldest = cache.begin();
                for (auto e = cache.begin(); e != cache.end(); ++e)
                    if (e->second.used < oldest->second.used) oldest = e;
                cache.erase (oldest);
            }
            it = cache.emplace (key, Entry { reduceTo (src, w, h), 0 }).first;
        }
        it->second.used = juce::Time::getMillisecondCounter();

        juce::Graphics::ScopedSaveState state (g);
        g.setOpacity (opacity);
        // Same pixel count as the area covers: drawn without resampling.
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (it->second.img, area, juce::RectanglePlacement::stretchToFit);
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
        const float from = bipolar ? 0.5f * (startAngle + endAngle) : startAngle;
        if (bipolar ? std::abs (v - 0.5f) > 0.002f : v > 0.002f)
        {
            juce::Path value;
            value.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, juce::jmin (from, angle), juce::jmax (from, angle), true);
            const auto col = enabled ? Colours::accent : Colours::faint;
            strokeGlow (g, value, col, arcW, size == Size::big ? 9.0f : 4.0f);
        }

        // Knob body (3D render with its own shadow).
        const char* sprite = size == Size::big ? "knob_big_png" : (size == Size::small ? "knob_small_png" : "knob_mini_png");
        if (image (sprite).isValid())
        {
            const auto area = dial.withSizeKeepingCentre (dial.getWidth() * 1.5f, dial.getHeight() * 1.5f);
            drawSharp (g, sprite, area, enabled ? 1.0f : 0.55f);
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
        // Values: clear and bright (Inter, not the thin mono face).
        g.setColour (size == Size::big ? Colours::accent : Colours::text);
        g.setFont (medium (size == Size::big ? 15.0f : 12.0f));
        g.drawText (valueText, text.removeFromTop (size == Size::big ? 22.0f : 16.0f), juce::Justification::centred, false);
        if (caption.isNotEmpty())
        {
            g.setColour (Colours::faint);
            g.setFont (medium (11.0f));
            g.drawText (caption, text.removeFromTop (16.0f), juce::Justification::centred, false);
        }
    }

    //==========================================================================
    juce::Rectangle<float> paintKey (juce::Graphics& g, juce::Rectangle<float> r, bool highlighted, bool down, bool lit,
                                     bool enabled, float radius)
    {
        const float travel = 2.0f;                   // how far the cap sinks when pressed
        auto base = r.withTrimmedBottom (travel);
        // Soft drop shadow under the key (shorter when pressed).
        g.setColour (juce::Colours::black.withAlpha (down ? 0.35f : 0.6f));
        g.fillRoundedRectangle (base.translated (0.0f, down ? 1.5f : 3.0f).expanded (0.5f), radius + 1.0f);

        auto key = down ? base.translated (0.0f, travel) : base;
        // Dark body: shows as the bevel under the cap.
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1b1c21), key.getX(), key.getY(),
                                                 juce::Colour (0xff040405), key.getX(), key.getBottom(), false));
        g.fillRoundedRectangle (key, radius);

        // The cap: slightly inset, with a taller bevel at the bottom than the top.
        auto cap = key.reduced (1.5f).withTrimmedBottom (down ? 1.0f : 3.0f);
        auto top = juce::Colour (down ? 0xff1d1e23 : 0xff2b2c33), bottom = juce::Colour (down ? 0xff111216 : 0xff16171b);
        if (highlighted && enabled) { top = top.brighter (0.12f); bottom = bottom.brighter (0.08f); }
        g.setGradientFill (juce::ColourGradient (top, cap.getX(), cap.getY(), bottom, cap.getX(), cap.getBottom(), false));
        g.fillRoundedRectangle (cap, radius - 1.0f);

        if (lit)
        {
            // Rose light coming through the cap, strongest at the top.
            g.setGradientFill (juce::ColourGradient (Colours::accent.withAlpha (0.30f), cap.getX(), cap.getY(),
                                                     Colours::accent.withAlpha (0.06f), cap.getX(), cap.getBottom(), false));
            g.fillRoundedRectangle (cap, radius - 1.0f);
        }

        // Top edge catches the light; a hairline outline separates the cap from its base.
        g.setColour (juce::Colours::white.withAlpha (lit ? 0.30f : (down ? 0.07f : 0.17f)));
        g.drawLine (cap.getX() + radius, cap.getY() + 0.75f, cap.getRight() - radius, cap.getY() + 0.75f, 1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.8f));
        g.drawRoundedRectangle (key.reduced (0.25f), radius, 0.8f);

        if (lit)
        {
            juce::Path ring;
            ring.addRoundedRectangle (key.expanded (1.5f), radius + 1.5f);
            strokeGlow (g, ring, Colours::accent, 1.4f, 5.0f);
        }
        if (! enabled)
        {
            g.setColour (Colours::background.withAlpha (0.45f));
            g.fillRoundedRectangle (key, radius);
        }
        return cap;
    }

    void Pill::paintButton (juce::Graphics& g, bool highlighted, bool down)
    {
        const bool on = getToggleState() || alwaysLit;
        auto cap = paintKey (g, getLocalBounds().toFloat().reduced (2.0f), highlighted, down || getToggleState(), on, isEnabled());
        if (progress >= 0.0f)
        {
            auto bar = cap.reduced (10.0f, 0.0f).withTop (cap.getBottom() - 5.0f).withHeight (2.0f);
            g.setColour (Colours::accentDeep);
            g.fillRect (bar);
            g.setColour (Colours::accent);
            g.fillRect (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, progress)));
        }
        g.setColour (on ? juce::Colours::white : (isEnabled() ? Colours::text : Colours::faint));
        drawTracked (g, getButtonText().toUpperCase(), cap, semi (juce::jmin (13.0f, cap.getHeight() * 0.38f)), 0.14f, juce::Justification::centred);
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
        // A recessed rectangular tray holding one 3D key per choice; the chosen key is pressed and lit.
        auto b = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (Colours::well);
        g.fillRoundedRectangle (b, 6.0f);
        g.setColour (juce::Colours::black.withAlpha (0.8f));
        g.drawRoundedRectangle (b.reduced (0.5f), 6.0f, 1.2f);
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.drawLine (b.getX() + 6.0f, b.getBottom() - 0.5f, b.getRight() - 6.0f, b.getBottom() - 0.5f, 1.0f);

        const auto inner = b.reduced (4.0f);
        const float w = inner.getWidth() / (float) labels.size();
        for (int i = 0; i < labels.size(); ++i)
        {
            auto seg = juce::Rectangle<float> (inner.getX() + w * (float) i, inner.getY(), w, inner.getHeight()).reduced (2.0f, 0.0f);
            const bool sel = i == current;
            auto cap = paintKey (g, seg, hover == i, sel, sel, isEnabled(), 4.0f);
            g.setColour (sel ? juce::Colours::white : Colours::muted);
            drawTracked (g, labels[i].toUpperCase(), cap, semi (juce::jmin (13.0f, cap.getHeight() * 0.42f)), 0.16f, juce::Justification::centred);
        }
    }

    void Segments::mouseDown (const juce::MouseEvent& e)
    {
        const int i = juce::jlimit (0, labels.size() - 1, (int) (e.position.x / ((float) getWidth() / (float) labels.size())));
        attachment.setValueAsCompleteGesture ((float) i);
    }

    void Segments::mouseMove (const juce::MouseEvent& e)
    {
        const int i = juce::jlimit (0, labels.size() - 1, (int) (e.position.x / ((float) getWidth() / (float) labels.size())));
        if (i != hover) { hover = i; repaint(); }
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
        // Descriptor in the same white as the name, a step smaller.
        g.setColour (Colours::text);
        // As large as fits before the end of the header area (the controls beside it start there).
        auto descFont = medium (16.0f);
        const float room = juce::jmax (80.0f, area.getRight() - nameArea.getRight() - 12.0f);
        float descW = juce::GlyphArrangement::getStringWidth (descFont.withExtraKerningFactor (0.24f), descriptor.toUpperCase()) + 4.0f;
        if (descW > room)
        {
            descFont = descFont.withHeight (descFont.getHeight() * room / descW);
            descW = room;
        }
        drawTracked (g, descriptor.toUpperCase(), juce::Rectangle<float> (nameArea.getRight() + 12.0f, nameArea.getY(), descW + 8.0f, nameArea.getHeight() - 5.0f),
                     descFont, 0.24f, juce::Justification::bottomLeft);

        // Brand: mark + RAZ BURG AUDIOCRAFTS under the name.
        auto brand = juce::Rectangle<float> (area.getX() + 1.0f, nameArea.getBottom() + 6.0f, 420.0f, 26.0f);
        brandMark (g, brand.removeFromLeft (26.0f));
        brand.removeFromLeft (10.0f);
        g.setColour (Colours::text.withAlpha (0.78f));
        drawTracked (g, "RAZ BURG AUDIOCRAFTS", brand, semi (14.0f), 0.26f, juce::Justification::centredLeft);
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
