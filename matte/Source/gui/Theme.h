#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <obsidian/Obsidian.h>

// Matte uses the Obsidian look (shared/obsidian) with its own turquoise glow (Velum is rose). These tokens keep the shared toolbar, menus,
// user guide and activation screens in the same black-glass palette.
namespace Theme
{
    inline const juce::Colour bg      { 0xff060709 };
    inline const juce::Colour surface { 0xff111216 };
    inline const juce::Colour raised  { 0xff1a1b20 };
    inline const juce::Colour line    { 0xff26282f };
    inline const juce::Colour text    { 0xffeceef2 };   // same as Obsidian::Colours (brighter small text)
    inline const juce::Colour muted   { 0xffa3a6af };
    inline const juce::Colour faint   { 0xff6e717b };
    inline const juce::Colour display { 0xff08080b };

    inline const juce::Colour brandTop    { 0xff1a4fc4 };
    inline const juce::Colour brandBottom { 0xff11287a };
    inline const juce::Colour brandBlue   { 0xff2fd8e6 };   // Matte's accent: turquoise glow
    inline const juce::Colour brandCyan   { 0xff9aeef5 };   // light turquoise (headings)
    inline const juce::Colour accent      { 0xff2fd8e6 };
    inline const juce::Colour warning     { 0xffffb04a };

    // Matte screen tokens.
    inline const juce::Colour rose        { 0xff2fd8e6 };   // (name kept from the first draft: the accent)
    inline const juce::Colour roseLight   { 0xff9aeef5 };
    inline const juce::Colour roseDeep    { 0xff0b4650 };
    inline const juce::Colour glassTop    { 0xff0d0e12 };
    inline const juce::Colour glassBottom { 0xff050507 };
    inline const juce::Colour metal       { 0xffb8bcc4 };
    inline const juce::Colour metalDark   { 0xff2a2c31 };

    // Graph labels and readouts: the clear Inter face (the thin mono face read too faint at real window sizes).
    inline juce::Font mono (float height) { return Obsidian::medium (height); }

    inline juce::Font font (float height, bool bold = false)
    {
        return bold ? Obsidian::semi (height) : Obsidian::medium (height);
    }

    inline juce::Font caps (float height, float kerning = 0.12f)
    {
        return Obsidian::semi (height).withExtraKerningFactor (kerning);
    }
}
