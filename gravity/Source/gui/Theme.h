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

    // Rack hardware
    inline const juce::Colour panel      { 0xff303236 };
    inline const juce::Colour panelLight { 0xff3a3d42 };
    inline const juce::Colour panelDark  { 0xff1d1e21 };
    inline const juce::Colour legend     { 0xfff1efe9 };   // white screen-printed labels
    inline const juce::Colour scale      { 0xffc9c6be };   // knob scale numbers
    inline const juce::Colour amber      { 0xffffae36 };
    inline const juce::Colour amberDim   { 0xff4a3416 };
    inline const juce::Colour vuFace     { 0xfff6e8c0 };
    inline const juce::Colour vuFaceEdge { 0xffd8b46a };
    inline const juce::Colour vuInk      { 0xff2a2620 };
    inline const juce::Colour vuRed      { 0xffc33b2c };
    inline const juce::Colour ledGreen   { 0xff7be07b };
    inline const juce::Colour ledYellow  { 0xfff4d34a };
    inline const juce::Colour ledRed     { 0xffff4a38 };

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
