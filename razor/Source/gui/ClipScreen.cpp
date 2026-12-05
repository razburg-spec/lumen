#include <rba/ParamValue.h>
#include "ClipScreen.h"
#include "Theme.h"
#include "../Parameters.h"

namespace
{
    const juce::Colour glass    { 0xff07090a };
    const juce::Colour ink      { 0xfff3d9a6 };   // backlit cream
    const juce::Colour inkDim   { 0xff8c7b5c };
    const juce::Colour hitRed   { 0xffff5a3c };   // clips on attacks
    const juce::Colour bodyBlue { 0xff6fb4ff };   // clips on the body
    const juce::Colour okGreen  { 0xff8fe08a };
    const juce::Colour warnAmb  { 0xffffb347 };

    constexpr float displayMax = 1.25f;   // linear amplitude at the edge of the map

    juce::Colour clipColour (float transientWeight)
    {
        return bodyBlue.interpolatedWith (hitRed, juce::jlimit (0.0f, 1.0f, transientWeight));
    }
}

ClipScreen::ClipScreen (RazorEngine& e, APVTS& s) : engine (e), state (s) {}

void ClipScreen::refresh()
{
    const float c = engine.meters.clipDb.load();
    if (c >= clipHold) { clipHold = c; clipHoldFrames = 30; }
    else if (--clipHoldFrames <= 0) clipHold = juce::jmax (0.0f, clipHold - 0.5f);
    const float a = engine.meters.audibilityDb.load();
    audShown = a > audShown ? a : audShown + (a - audShown) * 0.08f;
    repaint();
}

void ClipScreen::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (glass);
    g.fillRoundedRectangle (b, 3.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.045f), b.getX(), b.getY(), juce::Colours::transparentWhite, b.getX(), b.getCentreY(), false));
    g.fillRoundedRectangle (b.reduced (1.0f), 3.0f);
    g.reduceClipRegion (b.reduced (2.0f).toNearestInt());

    auto r = b.reduced (10.0f, 8.0f);
    auto top = r.removeFromTop (r.getHeight() * 0.62f);
    r.removeFromTop (6.0f);
    auto curveArea = top.removeFromRight (sideWidth > 0.0f ? sideWidth : top.getHeight());
    top.removeFromRight (10.0f);
    paintMap (g, top);
    if (sideWidth <= 0.0f)
        paintCurve (g, curveArea);
    paintReadouts (g, r);
}

juce::Rectangle<int> ClipScreen::sideArea() const
{
    auto r = getLocalBounds().toFloat().reduced (10.0f, 8.0f);
    auto top = r.removeFromTop (r.getHeight() * 0.62f);
    return top.removeFromRight (sideWidth > 0.0f ? sideWidth : top.getHeight()).toNearestInt();
}

void ClipScreen::paintMap (juce::Graphics& g, juce::Rectangle<float> w)
{
    const float mid = w.getCentreY(), half = w.getHeight() * 0.5f;
    auto yOf = [&] (float lin, float sign) { return mid - sign * half * juce::jmin (1.0f, lin / displayMax); };

    // Ceiling lines.
    const float ceil = juce::Decibels::decibelsToGain (rba::currentValue (state, ParamID::ceiling));
    g.setColour (warnAmb.withAlpha (0.45f));
    for (float s : { 1.0f, -1.0f })
    {
        const float y = yOf (ceil, s);
        for (float x = w.getX(); x < w.getRight(); x += 6.0f)
            g.drawLine (x, y, juce::jmin (x + 3.0f, w.getRight()), y, 1.0f);
    }
    g.setColour (inkDim.withAlpha (0.25f));
    g.drawHorizontalLine (juce::roundToInt (mid), w.getX(), w.getRight());

    auto& m = engine.meters;
    const int write = m.historyWrite.load();
    const int columns = (int) w.getWidth();
    juce::Path inPath, outPath;
    auto column = [&] (int k) { return (write - k + RazorEngine::Meters::historySize * 4) % RazorEngine::Meters::historySize; };
    inPath.startNewSubPath (w.getRight(), mid);
    outPath.startNewSubPath (w.getRight(), mid);
    for (int k = 0; k < columns; ++k)
    {
        const auto idx = (size_t) column (k);
        const float x = w.getRight() - (float) k;
        inPath.lineTo (x, yOf (m.histIn[idx].load(), 1.0f));
        outPath.lineTo (x, yOf (m.histOut[idx].load(), 1.0f));
    }
    for (int k = columns - 1; k >= 0; --k)
    {
        const auto idx = (size_t) column (k);
        const float x = w.getRight() - (float) k;
        inPath.lineTo (x, yOf (m.histIn[idx].load(), -1.0f));
        outPath.lineTo (x, yOf (m.histOut[idx].load(), -1.0f));
    }
    inPath.closeSubPath();
    outPath.closeSubPath();
    g.setColour (inkDim.withAlpha (0.30f));
    g.fillPath (inPath);
    g.setGradientFill (juce::ColourGradient (ink.withAlpha (0.85f), 0.0f, w.getY(), ink.withAlpha (0.85f), 0.0f, mid, true));
    g.setColour (ink.withAlpha (0.78f));
    g.fillPath (outPath);

    // Every clip, in colour, over the part of the wave it took away.
    for (int k = 0; k < columns; ++k)
    {
        const auto idx = (size_t) column (k);
        const float depth = m.histClip[idx].load();
        if (depth < 0.05f) continue;
        const float x = w.getRight() - (float) k;
        const float in = m.histIn[idx].load(), out = m.histOut[idx].load();
        const auto c = clipColour (m.histTrans[idx].load()).withAlpha (juce::jlimit (0.55f, 1.0f, 0.55f + depth * 0.08f));
        g.setColour (c);
        const float yi = yOf (in, 1.0f), yo = yOf (out, 1.0f);
        g.fillRect (x - 1.0f, yi, 1.0f, juce::jmax (1.5f, yo - yi));
        const float yi2 = yOf (in, -1.0f), yo2 = yOf (out, -1.0f);
        g.fillRect (x - 1.0f, yo2, 1.0f, juce::jmax (1.5f, yi2 - yo2));
    }

    g.setFont (Theme::caps (8.0f));
    g.setColour (inkDim);
    g.drawText ("CLIP MAP", w.withHeight (11.0f).translated (2.0f, 0.0f), juce::Justification::centredLeft, false);
    auto legend = w.withHeight (11.0f).withTrimmedLeft (w.getWidth() - 120.0f);
    g.setColour (hitRed);
    g.drawText ("ATTACK", legend.removeFromLeft (52.0f), juce::Justification::centredRight, false);
    g.setColour (bodyBlue);
    g.drawText ("BODY", legend, juce::Justification::centredRight, false);
}

void ClipScreen::paintCurve (juce::Graphics& g, juce::Rectangle<float> a)
{
    const float shapePct = rba::currentValue (state, ParamID::shape);
    const float warmth = rba::currentValue (state, ParamID::warmth) / 100.0f;
    auto box = a.reduced (2.0f, 12.0f).withSizeKeepingCentre (a.getWidth() - 4.0f, a.getWidth() - 4.0f);
    box = box.withHeight (juce::jmin (box.getHeight(), a.getHeight() - 14.0f)).withWidth (juce::jmin (box.getWidth(), a.getHeight() - 14.0f));
    box.setCentre (a.getCentreX(), a.getY() + 2.0f + box.getHeight() * 0.5f);

    constexpr float range = 1.6f;   // input range shown (x ceiling)
    auto px = [&] (float x) { return box.getCentreX() + x / range * box.getWidth() * 0.5f; };
    auto py = [&] (float y) { return box.getCentreY() - y / range * box.getHeight() * 0.5f; };

    g.setColour (inkDim.withAlpha (0.18f));
    g.drawRect (box, 1.0f);
    g.drawLine (box.getX(), box.getCentreY(), box.getRight(), box.getCentreY(), 1.0f);
    g.drawLine (box.getCentreX(), box.getY(), box.getCentreX(), box.getBottom(), 1.0f);
    g.setColour (warnAmb.withAlpha (0.4f));
    for (float c : { 1.0f, -1.0f })
        g.drawLine (box.getX(), py (c), box.getRight(), py (c), 1.0f);
    g.setColour (inkDim.withAlpha (0.45f));
    g.drawLine (px (-range), py (-range), px (range), py (range), 1.0f);

    juce::Path p;
    for (int i = 0; i <= 160; ++i)
    {
        const float x = -range + 2.0f * range * (float) i / 160.0f;
        const float y = RazorEngine::curve (x, shapePct / 100.0f, warmth);
        if (i == 0) p.startNewSubPath (px (x), py (y)); else p.lineTo (px (x), py (y));
    }
    g.setColour (ink);
    g.strokePath (p, juce::PathStrokeType (2.0f));

    g.setFont (Theme::caps (8.0f));
    g.setColour (inkDim);
    g.drawText ("CURVE", juce::Rectangle<float> (box.getX(), a.getY() - 1.0f, box.getWidth(), 11.0f), juce::Justification::centredLeft, false);
    g.setColour (ink);
    g.setFont (Theme::font (10.0f, true));
    g.drawText (shapeName (shapePct) + (warmth > 0.01f ? " + warm" : ""), juce::Rectangle<float> (box.getX(), box.getBottom() + 1.0f, box.getWidth(), 12.0f),
                juce::Justification::centred, false);
}

void ClipScreen::paintReadouts (juce::Graphics& g, juce::Rectangle<float> r)
{
    auto& m = engine.meters;
    auto cells = r.removeFromLeft (r.getWidth() * 0.52f);
    r.removeFromLeft (10.0f);

    struct Cell { const char* label; juce::String value; juce::Colour colour; };
    const float share = m.transientShare.load();
    const Cell cell[] = {
        { "CLIP", clipHold < 0.05f ? juce::String ("0.0") : "-" + juce::String (clipHold, 1), clipHold > 0.05f ? clipColour (share) : ink },
        { "ON ATTACKS", clipHold < 0.05f ? juce::String::fromUTF8 ("\xe2\x80\x94") : juce::String (juce::roundToInt (share * 100.0f)) + "%", ink },
        { "CLIPPED", juce::String (m.clippedPercent.load(), 1) + "%", ink },
    };
    const float cw = cells.getWidth() / 3.0f;
    for (int i = 0; i < 3; ++i)
    {
        auto c = cells.withX (cells.getX() + cw * (float) i).withWidth (cw);
        g.setColour (inkDim);
        g.setFont (Theme::caps (8.0f, 0.10f));
        g.drawFittedText (cell[i].label, c.removeFromTop (12.0f).withTrimmedRight (4.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
        g.setColour (cell[i].colour);
        g.setFont (Theme::font (i == 0 ? 22.0f : 17.0f, true));
        g.drawFittedText (cell[i].value, c.removeFromTop (26.0f).withTrimmedRight (6.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.6f);
    }

    // Audibility: removed energy against the signal, in three zones.
    const float lo = -60.0f, hi = -10.0f;
    const float aud = audShown;
    const char* zone = aud < -40.0f ? "Clean" : aud < -26.0f ? "Colour" : "Audible";
    const juce::Colour zc = aud < -40.0f ? okGreen : aud < -26.0f ? warnAmb : hitRed;
    g.setColour (inkDim);
    g.setFont (Theme::caps (8.0f, 0.10f));
    g.drawFittedText ("DISTORTION", r.removeFromTop (12.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
    auto line = r.removeFromTop (22.0f);
    g.setColour (aud > -119.0f ? zc : inkDim);
    g.setFont (Theme::font (17.0f, true));
    g.drawFittedText (aud > -119.0f ? juce::String (zone) : juce::String::fromUTF8 ("\xe2\x80\x94"), line.removeFromLeft (line.getWidth() * 0.55f).toNearestInt(),
                      juce::Justification::centredLeft, 1, 0.7f);
    g.setColour (inkDim);
    g.setFont (Theme::font (10.5f, true));
    if (aud > -119.0f)
        g.drawFittedText (juce::String (juce::roundToInt (aud)) + " dB", line.toNearestInt(), juce::Justification::centredRight, 1, 0.7f);

    auto bar = r.removeFromTop (12.0f).withSizeKeepingCentre (r.getWidth(), 7.0f);
    auto xOf = [&] (float db) { return bar.getX() + bar.getWidth() * (juce::jlimit (lo, hi, db) - lo) / (hi - lo); };
    g.setColour (okGreen.withAlpha (0.35f));
    g.fillRect (bar.withRight (xOf (-40.0f)));
    g.setColour (warnAmb.withAlpha (0.35f));
    g.fillRect (bar.withLeft (xOf (-40.0f)).withRight (xOf (-26.0f)));
    g.setColour (hitRed.withAlpha (0.35f));
    g.fillRect (bar.withLeft (xOf (-26.0f)));
    if (aud > -119.0f)
    {
        g.setColour (ink);
        const float x = xOf (aud);
        g.fillRect (juce::Rectangle<float> (x - 1.5f, bar.getY() - 3.0f, 3.0f, bar.getHeight() + 6.0f));
    }
}
