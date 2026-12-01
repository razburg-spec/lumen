#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

// Pro Partner Pack palette: rack-mounted studio hardware. Dark grey brushed panels, cream backlit
// meters, chrome knobs on black skirts, amber indicator lamps, white legends.
// The token names match the free plug-ins' Theme so the shared toolbar, manual and activation
// screens restyle themselves automatically.
namespace Theme
{
    // Shared tokens (toolbar, menus, manual, activation)
    inline const juce::Colour bg      { 0xff141516 };   // behind the rack
    inline const juce::Colour surface { 0xff222427 };
    inline const juce::Colour raised  { 0xff2d3034 };
    inline const juce::Colour line    { 0xff3f4348 };
    inline const juce::Colour text    { 0xffeeece6 };
    inline const juce::Colour muted   { 0xffaaa79f };
    inline const juce::Colour faint   { 0xff6d6c67 };
    inline const juce::Colour display { 0xff0e0f10 };

    inline const juce::Colour brandTop    { 0xff1a4fc4 };
    inline const juce::Colour brandBottom { 0xff11287a };
    inline const juce::Colour brandBlue   { 0xffffb347 };   // the pack's accent: amber lamp
    inline const juce::Colour brandCyan   { 0xffffd08a };   // light amber (headings)

    // Rack hardware. These follow the selected skin (see applySkin); the defaults are "Studio Grey".
    inline juce::Colour panel      { 0xff4a4c50 };
    inline juce::Colour legend     { 0xfff1efe9 };   // screen-printed labels
    inline juce::Colour scale      { 0xffc9c6be };   // knob scale numbers
    inline juce::Colour amber      { 0xffffae36 };
    inline juce::Colour amberDim   { 0xff4a3416 };
    inline juce::Colour amberInk   { 0xffffae36 };   // amber printed text (darker on a light panel)
    inline juce::Colour vuFace     { 0xfff6e8c0 };
    inline juce::Colour vuFaceEdge { 0xffd8b46a };
    inline juce::Colour vuInk      { 0xff2a2620 };
    inline const juce::Colour vuRed     { 0xffc33b2c };
    inline const juce::Colour ledGreen  { 0xff7be07b };
    inline const juce::Colour ledYellow { 0xfff4d34a };
    inline const juce::Colour ledRed    { 0xffff4a38 };

    // Skin: how the panel is built. Both follow the reference principle: a grey metal frame with
    // either black recessed sub-panels or outlined grey sections.
    enum class Finish { hammertone, brushed };
    inline int skin = 0;
    inline Finish finish = Finish::hammertone;
    inline bool lightPanel = false;      // dark legends on a light faceplate (unused by the current skins)
    inline bool insetSections = true;    // black recessed sub-panels

    inline const juce::StringArray& skinNames()
    {
        static const juce::StringArray n { "Black Inset", "Grey Panel" };
        return n;
    }

    inline void applySkin (int index)
    {
        skin = juce::jlimit (0, 1, index);
        panel = juce::Colour (skin == 0 ? 0xff4a4c50 : 0xff505257);
        legend = juce::Colour (0xfff2f1ee);
        scale = juce::Colour (0xffc8c7c3);
        amberInk = amber;
        finish = Finish::hammertone;
        insetSections = skin == 0;
    }

    inline juce::Font font (float height, bool bold = false)
    {
        return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain));
    }

    // Panel legends in the reference style: Title Case, bold, no extra spacing.
    inline juce::Font label (float height)
    {
        return font (height, true);
    }

    // Small spaced capitals.
    inline juce::Font caps (float height, float kerning = 0.12f)
    {
        return font (height, true).withExtraKerningFactor (kerning);
    }
}
