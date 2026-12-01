#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

// Surgical Partner Pack, "Obsidian" look (chosen by Raz 2026-12-01 for Velum and Matte):
// glossy black glass body, rose glow accent, glossy black knobs with metal sides, recessed glass screen,
// rack screws and metal side handles. The token names match the other plug-ins' Theme so the shared
// toolbar, manual and activation screens restyle themselves automatically.
// When the shared Obsidian kit (shared/obsidian) lands, these values move there.
namespace Theme
{
    inline const juce::Colour bg      { 0xff0b0b0d };
    inline const juce::Colour surface { 0xff17171a };
    inline const juce::Colour raised  { 0xff222226 };
    inline const juce::Colour line    { 0xff36363c };
    inline const juce::Colour text    { 0xfff3f1f2 };
    inline const juce::Colour muted   { 0xffa7a3a8 };
    inline const juce::Colour faint   { 0xff6c696f };
    inline const juce::Colour display { 0xff0a0a0c };

    inline const juce::Colour brandTop    { 0xff1a4fc4 };
    inline const juce::Colour brandBottom { 0xff11287a };
    inline const juce::Colour brandBlue   { 0xffff4f7b };   // the series accent: rose glow
    inline const juce::Colour brandCyan   { 0xffff8fab };   // light rose (headings)

    inline const juce::Colour rose      { 0xffff4f7b };
    inline const juce::Colour roseLight { 0xffff9cb5 };
    inline const juce::Colour roseDeep  { 0xff8a2440 };
    inline const juce::Colour glassTop  { 0xff2a2a2e };
    inline const juce::Colour glassBottom { 0xff111113 };
    inline const juce::Colour metal     { 0xffb9b9bf };
    inline const juce::Colour metalDark { 0xff5d5d63 };
    inline const juce::Colour warning   { 0xffffb45e };

    inline juce::Font font (float height, bool bold = false)
    {
        return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain));
    }

    inline juce::Font caps (float height, float kerning = 0.12f)
    {
        return font (height, true).withExtraKerningFactor (kerning);
    }

    inline juce::Font mono (float height)
    {
        return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), height, juce::Font::plain));
    }
}
