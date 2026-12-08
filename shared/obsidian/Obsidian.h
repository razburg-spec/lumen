#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

// The "Obsidian" look of the Surgical Partner Pack (Velum, Matte, ...): a black glass instrument in a
// rack frame (screws, metal handles), rose glow for everything that is active, glossy black knobs.
//
// The faceplate, knob bodies and frame are 3D renders (shared/obsidian/render3d, Blender); everything
// that moves or carries a value (pointers, arcs, text, the screen) is drawn live on top.
//
// Each plug-in that uses it embeds the fonts in shared/obsidian/fonts and its own renders
// (panel.jpg, knob_big.png, knob_small.png, knob_mini.png) with juce_add_binary_data.
namespace Obsidian
{
    using APVTS = juce::AudioProcessorValueTreeState;

    namespace Colours
    {
        inline const juce::Colour background { 0xff060709 };
        inline const juce::Colour glass      { 0xff0b0c10 };
        inline const juce::Colour screen     { 0xff08080b };
        inline const juce::Colour well       { 0xff040406 };
        inline const juce::Colour line       { 0xff23252c };
        inline const juce::Colour text       { 0xffeceef2 };
        inline const juce::Colour muted      { 0xffa3a6af };   // brighter (was 8a8d96): small text must read clearly
        inline const juce::Colour faint      { 0xff6e717b };   // (was 555862)
        // The glow colour of the plug-in (rose by default; each product may pick its own with setAccent).
        inline juce::Colour accent     { 0xffff4f7b };   // rose glow
        inline juce::Colour accentSoft { 0xffff8aa8 };
        inline juce::Colour accentDeep { 0xff6a1a30 };
        inline const juce::Colour warning    { 0xffffb04a };
    }

    // Gives the series' glow a product colour (Velum rose, Matte turquoise). Call once, before the
    // editor paints. Black and grey parts never change. One accent per binary: a host that links
    // several Obsidian products into one binary would need per-editor colours instead.
    inline void setAccent (juce::Colour glow, juce::Colour soft, juce::Colour deep)
    {
        Colours::accent = glow;
        Colours::accentSoft = soft;
        Colours::accentDeep = deep;
    }

    // Embedded typefaces (Inter / Inter Display / JetBrains Mono, SIL OFL).
    juce::Font display (float height);    // light, wide product names
    juce::Font semi (float height);       // labels
    juce::Font medium (float height);
    juce::Font mono (float height);       // values
    juce::Font caps (float height, float tracking = 0.16f);   // spaced semibold capitals

    // A binary resource image by its BinaryData name (cached).
    juce::Image image (const char* resourceName);

    // Draws a rendered image sharply at any window size and screen density: the source is reduced to
    // exactly the physical pixels it covers (in halving steps, so nothing aliases) and drawn 1:1.
    // Use it for every 3D render instead of g.drawImage.
    void drawSharp (juce::Graphics&, const char* resourceName, juce::Rectangle<float> area, float opacity = 1.0f);

    // Draws text with letter spacing (tracking in em) inside an area.
    void drawTracked (juce::Graphics&, const juce::String&, juce::Rectangle<float>, juce::Font, float trackingEm,
                      juce::Justification);

    // A soft glow under a path (several widening strokes).
    void strokeGlow (juce::Graphics&, const juce::Path&, juce::Colour, float width, float glowRadius);

    // Knob: pre-rendered glossy black body + live pointer, value arc and glow.
    class Knob : public juce::Component
    {
    public:
        enum class Size { big, small, mini };

        Knob (APVTS&, const juce::String& paramId, const juce::String& label, Size = Size::small);
        ~Knob() override;

        void paint (juce::Graphics&) override;
        void resized() override;

        void setLabel (const juce::String& l) { label = l; repaint(); }
        void setValueText (std::function<juce::String (float)> f) { formatter = std::move (f); repaint(); }
        void setCaption (const juce::String& c) { caption = c; repaint(); }   // optional line under the value (big knob)
        void setBipolar (bool b) { bipolar = b; repaint(); }   // value arc grows from the centre (e.g. a balance)
        juce::Rectangle<float> dialBounds() const;   // where the 3D knob sits (for the faceplate layout)
        float diameter() const;

        juce::Slider slider;

    private:
        class Invisible;
        std::unique_ptr<juce::LookAndFeel> invisible;
        APVTS& state;
        juce::String id, label, caption;
        Size size;
        bool bipolar = false;
        std::function<juce::String (float)> formatter;
        std::unique_ptr<APVTS::SliderAttachment> attachment;
    };

    // A rectangular, raised 3D key (the series' button shape): drop shadow, dark base, bevelled cap,
    // top-edge highlight; pressed keys sink, lit keys glow rose. Returns the cap face (for text).
    juce::Rectangle<float> paintKey (juce::Graphics&, juce::Rectangle<float> bounds, bool highlighted, bool down, bool lit,
                                     bool enabled = true, float radius = 5.0f);

    // Rectangular 3D key button with a rose ring and text when on.
    class Pill : public juce::Button
    {
    public:
        explicit Pill (const juce::String& buttonText) : juce::Button (buttonText) {}
        void paintButton (juce::Graphics&, bool highlighted, bool down) override;
        bool alwaysLit = false;   // a momentary action (Learn) that glows while something is running
        float progress = -1.0f;   // 0..1 draws a progress sweep along the pill
    };

    // Segmented selector for a choice parameter (e.g. SINGLE | DUAL | SENSE).
    class Segments : public juce::Component,
                     public juce::SettableTooltipClient
    {
    public:
        Segments (APVTS&, const juce::String& paramId, juce::StringArray labels);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
        int selected() const { return current; }
        std::function<void (int)> onChange;

    private:
        juce::StringArray labels;
        int current = 0, hover = -1;
        juce::ParameterAttachment attachment;
    };

    // The Raz Burg AudioCrafts mark (three arcs on a royal-blue tile).
    void brandMark (juce::Graphics&, juce::Rectangle<float> area);

    // Shared header: brand mark + "RAZ BURG AUDIOCRAFTS", product name + descriptor, series badge.
    void paintBrandHeader (juce::Graphics&, juce::Rectangle<float> area, const juce::String& product, const juce::String& descriptor);
    void paintSeriesBadge (juce::Graphics&, juce::Rectangle<float> area);   // "SURGICAL PARTNER PACK"
}
