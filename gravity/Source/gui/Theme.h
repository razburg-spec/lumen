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
    inline juce::Colour panel      { 0xff34363a };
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

    // Skin: the finish of the faceplate and the style of the knobs.
    enum class Finish { hammertone, brushed };
    enum class KnobStyle { chromeOnBlackSkirt, solidAluminium, blackWithSilverCap };
    inline int skin = 0;
    inline Finish finish = Finish::hammertone;
    inline KnobStyle knobStyle = KnobStyle::chromeOnBlackSkirt;
    inline bool lightPanel = false;   // dark legends on a light faceplate

    inline const juce::StringArray& skinNames()
    {
        static const juce::StringArray n { "Studio Grey", "Black Edition", "Silver Mastering" };
        return n;
    }

    inline void applySkin (int index)
    {
        skin = juce::jlimit (0, 2, index);
        switch (skin)
        {
            case 1:   // Black Edition: black anodised brushed aluminium, solid aluminium knobs, amber meters
                panel = juce::Colour (0xff1b1c1e); legend = juce::Colour (0xfff3f3f1); scale = juce::Colour (0xffb9b9b6);
                vuFace = juce::Colour (0xfffad48a); vuFaceEdge = juce::Colour (0xffd99a3a); vuInk = juce::Colour (0xff2b1d0e);
                finish = Finish::brushed; knobStyle = KnobStyle::solidAluminium; lightPanel = false; amberInk = amber;
                break;
            case 2:   // Silver Mastering: satin silver faceplate, black knobs with silver caps, cream meters
                panel = juce::Colour (0xffb8bbbf); legend = juce::Colour (0xff17181b); scale = juce::Colour (0xff34363a);
                vuFace = juce::Colour (0xfff7edd2); vuFaceEdge = juce::Colour (0xffd9c08a); vuInk = juce::Colour (0xff23211d);
                finish = Finish::brushed; knobStyle = KnobStyle::blackWithSilverCap; lightPanel = true; amberInk = juce::Colour (0xff9a4f00);
                break;
            default:  // Studio Grey: grey hammertone, chrome knobs on black skirts, cream meters
                panel = juce::Colour (0xff34363a); legend = juce::Colour (0xfff1efe9); scale = juce::Colour (0xffc9c6be);
                vuFace = juce::Colour (0xfff6e8c0); vuFaceEdge = juce::Colour (0xffd8b46a); vuInk = juce::Colour (0xff2a2620);
                finish = Finish::hammertone; knobStyle = KnobStyle::chromeOnBlackSkirt; lightPanel = false; amberInk = amber;
                break;
        }
    }

    inline juce::Font font (float height, bool bold = false)
    {
        return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain));
    }

    // Small spaced capitals used for every label.
    inline juce::Font caps (float height, float kerning = 0.12f)
    {
        return font (height, true).withExtraKerningFactor (kerning);
    }
}
