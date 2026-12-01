#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <obsidian/Obsidian.h>

// Velum uses the Obsidian look (shared/obsidian). These tokens keep the shared toolbar, menus,
// user guide and activation screens in the same black-glass palette.
namespace Theme
{
    inline const juce::Colour bg      { 0xff060709 };
    inline const juce::Colour surface { 0xff111216 };
    inline const juce::Colour raised  { 0xff1a1b20 };
    inline const juce::Colour line    { 0xff26282f };
    inline const juce::Colour text    { 0xffdcdee4 };
    inline const juce::Colour muted   { 0xff8a8d96 };
    inline const juce::Colour faint   { 0xff555862 };
    inline const juce::Colour display { 0xff08080b };

    inline const juce::Colour brandTop    { 0xff1a4fc4 };
    inline const juce::Colour brandBottom { 0xff11287a };
    inline const juce::Colour brandBlue   { 0xffff4f7b };   // the series accent: rose glow
    inline const juce::Colour brandCyan   { 0xffff8aa8 };   // light rose (headings)
    inline const juce::Colour accent      { 0xffff4f7b };
    inline const juce::Colour warning     { 0xffffb04a };

    inline juce::Font font (float height, bool bold = false)
    {
        return bold ? Obsidian::semi (height) : Obsidian::medium (height);
    }

    inline juce::Font caps (float height, float kerning = 0.12f)
    {
        return Obsidian::semi (height).withExtraKerningFactor (kerning);
    }
}
