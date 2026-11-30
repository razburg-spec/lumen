#include <rba/ParamValue.h>
#include "LoudnessScreen.h"
#include "Theme.h"
#include "../Parameters.h"

namespace
{
    const juce::Colour glass   { 0xff07090a };
    const juce::Colour ink     { 0xfff3d9a6 };   // backlit cream
    const juce::Colour inkDim  { 0xff8c7b5c };
    const juce::Colour grRed   { 0xffff5a3c };
    const juce::Colour okGreen { 0xff8fe08a };

    juce::String lufsText (float v) { return v <= -99.0f ? juce::String::fromUTF8 ("\xe2\x80\x94") : juce::String (v, 1); }
    float levelToY (float linear, float top, float h)
    {
        const float t = juce::jlimit (0.0f, 1.0f, linear);   // linear amplitude, like a waveform
        return top + h * (1.0f - t);
    }
}

LoudnessScreen::LoudnessScreen (VertexEngine& e, APVTS& s) : engine (e), state (s)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void LoudnessScreen::flash (const juce::String& message, double seconds)
{
    flashText = message;
    flashUntil = juce::Time::getMillisecondCounterHiRes() / 1000.0 + seconds;
    repaint();
}

juce::Rectangle<float> LoudnessScreen::waveArea() const
{
    return getLocalBounds().toFloat().reduced (10.0f, 9.0f).withHeight ((float) getHeight() * 0.50f);
}

juce::Rectangle<float> LoudnessScreen::targetArea() const
{
    auto r = getLocalBounds().toFloat().reduced (10.0f, 6.0f);
    return r.removeFromBottom (18.0f).removeFromLeft (r.getWidth() * 0.62f);
}

void LoudnessScreen::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (glass);
    g.fillRoundedRectangle (b, 3.0f);
    // Faint glass sheen.
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.045f), b.getX(), b.getY(), juce::Colours::transparentWhite, b.getX(), b.getCentreY(), false));
    g.fillRoundedRectangle (b.reduced (1.0f), 3.0f);
    // Nothing may spill past the glass, whatever the fonts or the scale.
    g.reduceClipRegion (b.reduced (2.0f).toNearestInt());

    // Rolling waveform with gain reduction.
    const auto w = waveArea();
    g.setColour (inkDim.withAlpha (0.18f));
    for (float db : { -3.0f, -6.0f, -12.0f })
    {
        const float y = levelToY (juce::Decibels::decibelsToGain (db), w.getY(), w.getHeight());
        g.drawHorizontalLine (juce::roundToInt (y), w.getX(), w.getRight());
    }
    g.setFont (Theme::font (8.5f));
    g.setColour (inkDim.withAlpha (0.7f));
    for (float db : { -3.0f, -6.0f, -12.0f })
        g.drawText (juce::String ((int) db), juce::Rectangle<float> (w.getRight() - 22.0f, levelToY (juce::Decibels::decibelsToGain (db), w.getY(), w.getHeight()) - 10.0f, 22.0f, 10.0f),
                    juce::Justification::centredRight, false);

    auto& m = engine.meters;
    const int write = m.historyWrite.load();
    const int columns = (int) w.getWidth() - 24;
    juce::Path inPath, outPath, grPath;
    inPath.startNewSubPath (w.getX() + (float) columns, w.getBottom());
    outPath.startNewSubPath (w.getX() + (float) columns, w.getBottom());
    grPath.startNewSubPath (w.getX() + (float) columns, w.getY());
    for (int k = 0; k < columns; ++k)
    {
        const int idx = (write - k + VertexEngine::Meters::historySize * 4) % VertexEngine::Meters::historySize;
        const float x = w.getX() + (float) (columns - k);
        inPath.lineTo (x, levelToY (m.histIn[(size_t) idx].load(), w.getY(), w.getHeight()));
        outPath.lineTo (x, levelToY (m.histOut[(size_t) idx].load(), w.getY(), w.getHeight()));
        grPath.lineTo (x, w.getY() + juce::jmin (w.getHeight() * 0.5f, m.histGr[(size_t) idx].load() / 12.0f * w.getHeight() * 0.5f));
    }
    for (auto* p : { &inPath, &outPath })
    {
        p->lineTo (w.getX(), w.getBottom());
        p->closeSubPath();
    }
    grPath.lineTo (w.getX(), w.getY());
    grPath.closeSubPath();
    g.setColour (inkDim.withAlpha (0.35f));
    g.fillPath (inPath);
    g.setGradientFill (juce::ColourGradient (ink.withAlpha (0.85f), 0.0f, w.getY(), ink.withAlpha (0.35f), 0.0f, w.getBottom(), false));
    g.fillPath (outPath);
    g.setColour (grRed.withAlpha (0.75f));
    g.fillPath (grPath);
    g.setColour (grRed);
    g.setFont (Theme::caps (8.5f));
    g.drawText ("GR", juce::Rectangle<float> (w.getX() + 2.0f, w.getY() + 1.0f, 30.0f, 10.0f), juce::Justification::centredLeft, false);

    // Readouts.
    auto r = b.reduced (10.0f, 6.0f);
    r.removeFromTop (w.getHeight() + 8.0f);
    auto bottomRow = r.removeFromBottom (18.0f);
    const auto& t = Choices::targets()[(size_t) juce::jlimit (0, (int) Choices::targets().size() - 1,
                                                              juce::roundToInt (rba::currentValue (state, ParamID::target)))];
    const float st = engine.loudness.shortTerm(), integ = engine.loudness.integrated();

    struct Cell { const char* label; juce::String value; juce::Colour colour; bool big; };
    const float tp = m.truePeakMaxDb.load();
    const Cell cells[] = {
        { "SHORT TERM", lufsText (st), ink, true },
        { "INTEGRATED", lufsText (integ), integ > -99.0f && std::abs (integ - t.lufs) <= 1.0f ? okGreen : ink, true },
        { "MOMENTARY", lufsText (engine.loudness.momentary()), ink, false },
        { "RANGE LU", juce::String (engine.loudness.range(), 1), ink, false },
        { "TRUE PEAK", tp <= -99.0f ? juce::String::fromUTF8 ("\xe2\x80\x94") : juce::String (tp, 1), tp > t.ceiling + 0.05f ? grRed : ink, false },
    };
    const float cellW = r.getWidth() / 5.0f;
    for (int i = 0; i < 5; ++i)
    {
        auto c = r.withX (r.getX() + cellW * (float) i).withWidth (cellW);
        g.setColour (inkDim);
        g.setFont (Theme::caps (8.0f, 0.10f));
        g.drawFittedText (cells[i].label, c.removeFromTop (12.0f).withTrimmedRight (4.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
        g.setColour (cells[i].colour);
        g.setFont (Theme::font (cells[i].big ? 22.0f : 17.0f, true));
        g.drawFittedText (cells[i].value, c.removeFromTop (26.0f).withTrimmedRight (6.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.6f);
    }

    // Target line and correlation.
    const bool flashing = juce::Time::getMillisecondCounterHiRes() / 1000.0 < flashUntil;
    g.setFont (Theme::font (11.0f, true));
    if (flashing)
    {
        g.setColour (okGreen);
        g.drawFittedText (flashText, bottomRow.toNearestInt(), juce::Justification::centredLeft, 1);
    }
    else if (engine.assistant.state.load() == VertexEngine::Assistant::listening)
    {
        g.setColour (ink);
        g.drawFittedText ("Assistant listening... play the loudest part of the song  " + juce::String (juce::roundToInt (engine.assistant.progress.load() * 100.0f)) + "%",
                          bottomRow.toNearestInt(), juce::Justification::centredLeft, 1, 0.75f);
    }
    else
    {
        g.setColour (inkDim);
        juce::String line = juce::String ("TARGET  ") + t.name + juce::String::fromUTF8 (" LUFS  \xe2\x96\xbe");
        if (integ > -99.0f)
        {
            const float d = integ - t.lufs;
            line << "     " << (d >= 0 ? "+" : "") << juce::String (d, 1) << " LU";
        }
        // Correlation meter on the right, its -1 / +1 labels inside the row.
        auto meterRow = bottomRow.removeFromRight (140.0f);
        bottomRow.removeFromRight (10.0f);
        g.drawFittedText (line, bottomRow.toNearestInt(), juce::Justification::centredLeft, 1, 0.75f);

        const float corr = juce::jlimit (-1.0f, 1.0f, m.correlation.load());
        g.setFont (Theme::font (8.5f, true));
        auto minusLabel = meterRow.removeFromLeft (14.0f);
        auto plusLabel = meterRow.removeFromRight (14.0f);
        auto cr = meterRow.reduced (3.0f, 0.0f).withSizeKeepingCentre (meterRow.getWidth() - 6.0f, 8.0f);
        g.setColour (inkDim.withAlpha (0.3f));
        g.fillRoundedRectangle (cr, 2.0f);
        const float cx = cr.getCentreX() + corr * cr.getWidth() * 0.5f;
        g.setColour (corr < 0.0f ? grRed : okGreen);
        g.fillRect (juce::Rectangle<float> (juce::jmin (cx, cr.getCentreX()), cr.getY(), std::abs (cx - cr.getCentreX()), cr.getHeight()).getIntersection (cr));
        g.setColour (inkDim);
        g.drawText ("-1", minusLabel, juce::Justification::centredRight, false);
        g.drawText ("+1", plusLabel, juce::Justification::centredLeft, false);
    }
}

void LoudnessScreen::mouseDown (const juce::MouseEvent& e)
{
    if (targetArea().contains (e.position))
        showTargetMenu();
    else
        engine.meters.resetRequested = true;
}

void LoudnessScreen::showTargetMenu()
{
    juce::PopupMenu menu;
    const int current = juce::roundToInt (rba::currentValue (state, ParamID::target));
    int id = 1;
    for (auto& t : Choices::targets())
    {
        menu.addItem (id, juce::String (t.name) + " LUFS  (ceiling " + juce::String (t.ceiling, 1) + " dBTP)", true, id - 1 == current);
        ++id;
    }
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this] (int result)
    {
        if (result <= 0) return;
        auto* p = state.getParameter (ParamID::target);
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) (result - 1)));
        p->endChangeGesture();
        repaint();
    });
}
