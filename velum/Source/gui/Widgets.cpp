#include "Widgets.h"

void drawBrandMark (juce::Graphics& g, juce::Rectangle<float> area)
{
    // Concept C "Three Arcs", drawn from the 512-unit master in rbac-mark.svg.
    const auto u = area.getWidth() / 512.0f;
    const auto corner = 118.0f * u;
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2a63e0), area.getCentreX(), area.getY(),
                                             Theme::brandBottom, area.getCentreX(), area.getBottom(), false));
    g.fillRoundedRectangle (area, corner);
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.18f), area.getCentreX(), area.getY(),
                                             juce::Colours::white.withAlpha (0.0f), area.getCentreX(), area.getCentreY(), false));
    g.fillRoundedRectangle (area, corner);
    g.setColour (juce::Colours::white.withAlpha (0.14f));
    g.drawRoundedRectangle (area.reduced (1.5f * u), corner, 3.0f * u);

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
