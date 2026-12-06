#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <obsidian/Obsidian.h>

// Keel uses the Obsidian look (shared/obsidian) with its own amber glow (Velum rose, Matte turquoise). These tokens keep the shared toolbar, menus,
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
    inline const juce::Colour brandBlue   { 0xffff8a3d };   // Keel's accent: amber glow
    inline const juce::Colour brandCyan   { 0xffffc29a };   // light amber (headings)
    inline const juce::Colour accent      { 0xffff8a3d };
    inline const juce::Colour warning     { 0xffffb04a };

    // Keel screen tokens: the kick glows amber (the accent), the bass steel blue.
    inline const juce::Colour rose        { 0xffff8a3d };   // the accent (name shared with the series' files)
    inline const juce::Colour roseLight   { 0xffffc29a };
    inline const juce::Colour roseDeep    { 0xff5a2a0e };
    inline const juce::Colour kick        { 0xffff8a3d };
    inline const juce::Colour bass        { 0xff7fa6ff };
    inline const juce::Colour bassDeep    { 0xff1c2a55 };
    inline const juce::Colour glassTop    { 0xff0d0e12 };
    inline const juce::Colour glassBottom { 0xff050507 };
    inline const juce::Colour metal       { 0xffb8bcc4 };
    inline const juce::Colour metalDark   { 0xff2a2c31 };

    inline juce::Font mono (float height) { return Obsidian::mono (height); }

    inline juce::Font font (float height, bool bold = false)
    {
        return bold ? Obsidian::semi (height) : Obsidian::medium (height);
    }

    inline juce::Font caps (float height, float kerning = 0.12f)
    {
        return Obsidian::semi (height).withExtraKerningFactor (kerning);
    }
}
