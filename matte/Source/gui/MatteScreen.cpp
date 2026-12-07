#include "MatteScreen.h"

namespace
{
    constexpr float minHz = 20.0f, maxHz = 20000.0f;
    constexpr float specTop = 6.0f, specBottom = -90.0f;
    constexpr float cutRange = 12.0f;

    juce::String hzText (float hz)
    {
        if (hz >= 1000.0f)
            return juce::String (hz / 1000.0f, hz >= 10000.0f ? 1 : (hz >= 2000.0f ? 1 : 2)).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + "k";
        return juce::String (juce::roundToInt (hz));
    }
}

MatteScreen::MatteScreen (MatteProcessor& p)
    : processor (p),
      lowAttachment (*p.apvts.getParameter (ParamID::rangeLow), [this] (float v) { lowHz = v; repaint(); }),
      highAttachment (*p.apvts.getParameter (ParamID::rangeHigh), [this] (float v) { highHz = v; repaint(); })
{
    lowAttachment.sendInitialUpdate();
    highAttachment.sendInitialUpdate();
    shown.inDb.fill (specBottom);
    shown.outDb.fill (specBottom);
    refreshNodes();
}

void MatteScreen::resized()
{
    auto r = getLocalBounds().toFloat().reduced (14.0f, 12.0f);
    strip = r.removeFromBottom (64.0f);
    r.removeFromBottom (6.0f);
    plot = r;
}

float MatteScreen::xForHz (float hz) const
{
    return plot.getX() + plot.getWidth() * std::log (juce::jlimit (minHz, maxHz, hz) / minHz) / std::log (maxHz / minHz);
}

float MatteScreen::hzForX (float x) const
{
    return minHz * std::pow (maxHz / minHz, juce::jlimit (0.0f, 1.0f, (x - plot.getX()) / plot.getWidth()));
}

float MatteScreen::yForDb (float db) const
{
    return juce::jmap (juce::jlimit (specBottom, specTop, db), specTop, specBottom, plot.getY() + 40.0f, plot.getBottom());
}

float MatteScreen::yForCut (float cut) const
{
    const float base = plot.getY() + 40.0f;
    return base + juce::jlimit (0.0f, cutRange, cut) / cutRange * plot.getHeight() * 0.42f;
}

juce::Path MatteScreen::smoothPath (const float* v, bool spectrum) const
{
    // Catmull-Rom spline through every display point, as cubic Bezier segments.
    const int n = MatteEngine::displayPoints;
    std::vector<juce::Point<float>> pts ((size_t) n);
    for (int i = 0; i < n; ++i)
        pts[(size_t) i] = { xForHz (MatteEngine::displayHz (i)), spectrum ? yForDb (v[i]) : yForCut (v[i]) };

    juce::Path p;
    p.startNewSubPath (pts[0]);
    for (int i = 0; i + 1 < n; ++i)
    {
        const auto p0 = pts[(size_t) juce::jmax (0, i - 1)], p1 = pts[(size_t) i], p2 = pts[(size_t) i + 1], p3 = pts[(size_t) juce::jmin (n - 1, i + 2)];
        const juce::Point<float> c1 (p1.x + (p2.x - p0.x) / 6.0f, p1.y + (p2.y - p0.y) / 6.0f);
        const juce::Point<float> c2 (p2.x - (p3.x - p1.x) / 6.0f, p2.y - (p3.y - p1.y) / 6.0f);
        p.cubicTo (c1, c2, p2);
    }
    return p;
}

void MatteScreen::refreshNodes()
{
    nodes = processor.getNodes();
    repaint();
}

void MatteScreen::poll()
{
    if (processor.getEngine().readDisplay (target))
        haveData = true;
    if (! haveData)
        return;
    // Ease toward the newest frame so the curves glide instead of jumping.
    constexpr float k = 0.35f;
    for (int i = 0; i < MatteEngine::displayPoints; ++i)
    {
        shown.inDb[(size_t) i] += k * (target.inDb[(size_t) i] - shown.inDb[(size_t) i]);
        shown.outDb[(size_t) i] += k * (target.outDb[(size_t) i] - shown.outDb[(size_t) i]);
        shown.cutDb[(size_t) i] += k * (target.cutDb[(size_t) i] - shown.cutDb[(size_t) i]);
    }
    repaint();
}

void MatteScreen::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    g.setColour (Obsidian::Colours::screen);
    g.fillRoundedRectangle (bounds, 8.0f);

    // Grid
    g.setFont (Theme::mono (11.0f));
    for (float hz : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    {
        const float x = xForHz (hz);
        g.setColour (juce::Colours::white.withAlpha (0.045f));
        g.drawVerticalLine (juce::roundToInt (x), plot.getY() + 34.0f, plot.getBottom());
        g.setColour (Theme::muted.withAlpha (0.8f));
        g.drawText (hzText (hz), juce::Rectangle<float> (x - 30.0f, plot.getBottom() - 20.0f, 60.0f, 18.0f), juce::Justification::centred);
    }
    for (float db : { -12.0f, -24.0f, -36.0f, -48.0f, -60.0f, -72.0f })
    {
        g.setColour (juce::Colours::white.withAlpha (0.03f));
        g.drawHorizontalLine (juce::roundToInt (yForDb (db)), plot.getX(), plot.getRight());
    }

    g.saveState();
    g.reduceClipRegion (plot.toNearestInt());

    // Spectrum before (filled) and after (line)
    if (haveData)
    {
        auto pre = smoothPath (shown.inDb.data(), true);
        auto fill = pre;
        fill.lineTo (plot.getRight(), plot.getBottom());
        fill.lineTo (plot.getX(), plot.getBottom());
        fill.closeSubPath();
        g.setGradientFill (juce::ColourGradient (Theme::roseDeep.withAlpha (0.55f), 0.0f, plot.getY() + 40.0f,
                                                 Theme::roseDeep.withAlpha (0.18f), 0.0f, plot.getBottom(), false));
        g.fillPath (fill);
        g.setColour (Theme::faint.withAlpha (0.6f));
        g.strokePath (pre, juce::PathStrokeType (1.2f, juce::PathStrokeType::curved));

        auto post = smoothPath (shown.outDb.data(), true);
        g.setColour (Theme::rose.withAlpha (0.9f));
        g.strokePath (post, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved));
    }

    // Range: dim what is outside
    {
        const float xl = xForHz (lowHz), xh = xForHz (highHz);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRect (juce::Rectangle<float> (plot.getX(), plot.getY(), xl - plot.getX(), plot.getHeight()));
        g.fillRect (juce::Rectangle<float> (xh, plot.getY(), plot.getRight() - xh, plot.getHeight()));
    }

    // Reduction curve
    {
        std::array<float, MatteEngine::displayPoints> cut {};
        for (int i = 0; i < MatteEngine::displayPoints; ++i)
            cut[(size_t) i] = haveData ? shown.cutDb[(size_t) i] : 0.0f;
        auto curve = smoothPath (cut.data(), false);
        for (int i = 3; i >= 1; --i)
        {
            g.setColour (Theme::rose.withAlpha (0.06f * (float) (4 - i)));
            g.strokePath (curve, juce::PathStrokeType (2.4f * (1.0f + 1.5f * (float) i), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setColour (Theme::rose);
        g.strokePath (curve, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // Range handles
    for (int h = 0; h < 2; ++h)
    {
        const float x = xForHz (h == 0 ? lowHz : highHz);
        g.setColour (Theme::rose.withAlpha (hoverHandle == h || dragHandle == h ? 0.9f : 0.55f));
        g.drawLine (x, plot.getY() + 30.0f, x, plot.getBottom(), 1.4f);
        auto grip = juce::Rectangle<float> (12.0f, 40.0f).withCentre ({ x, plot.getCentreY() + 20.0f });
        g.setColour (Theme::rose);
        g.fillRoundedRectangle (grip, 6.0f);
        g.setColour (juce::Colours::white.withAlpha (0.5f));
        g.drawLine (x, grip.getY() + 10.0f, x, grip.getBottom() - 10.0f, 1.0f);
        if (h == 0)
        {
            g.setFont (Theme::mono (11.0f));
            g.setColour (Theme::rose.withAlpha (0.9f));
            g.drawText ("RANGE", juce::Rectangle<float> (x + 12.0f, grip.getCentreY() - 9.0f, 80.0f, 18.0f), juce::Justification::centredLeft);
        }
    }

    // Learned nodes
    for (int i = 0; i < (int) nodes.size(); ++i)
    {
        const auto& n = nodes[(size_t) i];
        const juce::Point<float> c (xForHz (n.hz), yForCut (n.cutDb));
        if (! n.enabled)
        {
            // Bypassed: a grey ring with OFF, still there to switch back on.
            const float rr = (hoverNode == i || dragNode == i) ? 10.0f : 8.0f;
            g.setColour (juce::Colours::black.withAlpha (0.85f));
            g.fillEllipse (juce::Rectangle<float> (rr * 2.0f, rr * 2.0f).withCentre (c));
            g.setColour (Theme::faint);
            g.drawEllipse (juce::Rectangle<float> (rr * 2.0f, rr * 2.0f).withCentre (c), 1.6f);
            g.setFont (Theme::mono (10.0f));
            g.drawText ("OFF", juce::Rectangle<float> (c.x - 50.0f, c.y + 11.0f, 100.0f, 15.0f), juce::Justification::centred);
            continue;
        }
        const float r = (hoverNode == i || dragNode == i) ? 10.0f : 8.0f;
        g.setColour (juce::Colours::black.withAlpha (0.85f));
        g.fillEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c));
        g.setColour (Theme::roseLight);
        g.drawEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c), 2.0f);
        if (n.locked)
        {
            g.setColour (Theme::roseLight);
            g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre (c));
        }
        g.setColour (Theme::rose);
        g.setFont (Theme::font (13.5f, true));
        g.drawText (hzText (n.hz), juce::Rectangle<float> (c.x - 50.0f, c.y + 11.0f, 100.0f, 17.0f), juce::Justification::centred);
        g.setColour (Theme::text);
        g.setFont (Theme::mono (11.0f));
        g.drawText ("-" + juce::String (n.cutDb, 1) + " dB", juce::Rectangle<float> (c.x - 50.0f, c.y + 27.0f, 100.0f, 15.0f), juce::Justification::centred);
    }
    g.restoreState();

    // Status line
    g.setColour (Theme::rose);
    g.setFont (Theme::caps (12.0f, 0.14f));
    g.drawText (status, juce::Rectangle<float> (plot.getX() + 8.0f, plot.getY() + 4.0f, plot.getWidth() * 0.7f, 24.0f), juce::Justification::centredLeft);

    // Softening activity: one bar per 1/4 octave, height = current cut
    {
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRoundedRectangle (strip, 8.0f);
        g.setColour (Theme::muted);
        g.setFont (Theme::caps (9.5f, 0.12f));
        g.drawText ("SOFTENING ACTIVITY", strip.reduced (10.0f, 4.0f), juce::Justification::topRight);
        const int bands = 40;
        for (int b = 0; b < bands; ++b)
        {
            const int i0 = b * MatteEngine::displayPoints / bands, i1 = (b + 1) * MatteEngine::displayPoints / bands;
            float m = 0.0f;
            for (int i = i0; i < i1; ++i)
                m = juce::jmax (m, haveData ? shown.cutDb[(size_t) i] : 0.0f);
            const float x0 = xForHz (MatteEngine::displayHz (i0)), x1 = xForHz (MatteEngine::displayHz (juce::jmin (i1, MatteEngine::displayPoints - 1)));
            const float h = juce::jlimit (0.0f, strip.getHeight() - 14.0f, m / 6.0f * (strip.getHeight() - 14.0f));
            if (h < 1.0f) continue;
            auto bar = juce::Rectangle<float> (x0 + 2.0f, strip.getBottom() - 6.0f - h, juce::jmax (2.0f, x1 - x0 - 4.0f), h);
            g.setColour (m > 9.0f ? Theme::warning : Theme::rose);   // over-processing warning
            g.fillRoundedRectangle (bar, 2.0f);
        }
    }
}

//==============================================================================
int MatteScreen::nodeAt (juce::Point<float> p) const
{
    for (int i = (int) nodes.size() - 1; i >= 0; --i)
        if (p.getDistanceFrom ({ xForHz (nodes[(size_t) i].hz), yForCut (nodes[(size_t) i].cutDb) }) < 16.0f)
            return i;
    return -1;
}

int MatteScreen::handleAt (juce::Point<float> p) const
{
    if (! plot.contains (p)) return -1;
    for (int h = 0; h < 2; ++h)
        if (std::abs (p.x - xForHz (h == 0 ? lowHz : highHz)) < 9.0f)
            return h;
    return -1;
}

void MatteScreen::mouseMove (const juce::MouseEvent& e)
{
    const int n = nodeAt (e.position), h = n < 0 ? handleAt (e.position) : -1;
    if (n != hoverNode || h != hoverHandle)
    {
        hoverNode = n; hoverHandle = h;
        setMouseCursor (n >= 0 ? juce::MouseCursor::DraggingHandCursor
                               : (h >= 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor));
        repaint();
    }
}

void MatteScreen::mouseDown (const juce::MouseEvent& e)
{
    const int n = nodeAt (e.position);
    if (e.mods.isPopupMenu())
    {
        if (n >= 0) showNodeMenu (n);
        else showScreenMenu();
        return;
    }
    if (n >= 0)
    {
        if (e.mods.isAltDown())   // Alt-click: bypass / switch back on
        {
            nodes[(size_t) n].enabled = ! nodes[(size_t) n].enabled;
            processor.setNodes (nodes);
            return;
        }
        dragNode = n;
        return;
    }
    dragHandle = handleAt (e.position);
    if (dragHandle == 0) lowAttachment.beginGesture();
    if (dragHandle == 1) highAttachment.beginGesture();
}

void MatteScreen::mouseDrag (const juce::MouseEvent& e)
{
    if (dragNode >= 0)
    {
        auto& n = nodes[(size_t) dragNode];
        n.hz = juce::jlimit (20.0f, 20000.0f, hzForX (e.position.x));
        const float base = plot.getY() + 40.0f;
        n.cutDb = juce::jlimit (0.0f, cutRange, (e.position.y - base) / (plot.getHeight() * 0.42f) * cutRange);
        processor.setNodes (nodes);
        repaint();
        return;
    }
    if (dragHandle >= 0)
    {
        const float hz = hzForX (e.position.x);
        if (dragHandle == 0) lowAttachment.setValueAsPartOfGesture (juce::jmin (hz, highHz * 0.9f));
        else                 highAttachment.setValueAsPartOfGesture (juce::jmax (hz, lowHz * 1.1f));
    }
}

void MatteScreen::mouseUp (const juce::MouseEvent&)
{
    if (dragHandle == 0) lowAttachment.endGesture();
    if (dragHandle == 1) highAttachment.endGesture();
    dragHandle = -1;
    dragNode = -1;
}

void MatteScreen::showNodeMenu (int index)
{
    juce::PopupMenu m, width;
    const auto& n = nodes[(size_t) index];
    m.addSectionHeader (hzText (n.hz) + "Hz" + (n.enabled ? juce::String() : juce::String ("  (off)")));
    m.addItem (1, n.enabled ? "Bypass" : "Switch on");
    m.addItem (6, "Set frequency...");
    const float widths[] = { 1.0f / 12.0f, 1.0f / 6.0f, 1.0f / 3.0f, 2.0f / 3.0f };
    const char* widthNames[] = { "Narrow (1/12 oct)", "Medium (1/6 oct)", "Wide (1/3 oct)", "Very wide (2/3 oct)" };
    for (int i = 0; i < 4; ++i)
        width.addItem (10 + i, widthNames[i], true, std::abs (n.widthOct - widths[i]) < 0.01f);
    m.addSubMenu ("Width", width);
    m.addItem (2, n.locked ? "Unlock (Relearn may replace it)" : "Lock (keep through Relearn)");
    m.addItem (3, "Reset depth to learned value", n.excessDb > 0.0f);
    m.addSeparator();
    m.addItem (4, "Delete");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(),
                     [safe = juce::Component::SafePointer<MatteScreen> (this), index] (int r)
                     {
                         if (safe == nullptr || r == 0 || index >= (int) safe->nodes.size()) return;
                         auto& node = safe->nodes[(size_t) index];
                         const float w[] = { 1.0f / 12.0f, 1.0f / 6.0f, 1.0f / 3.0f, 2.0f / 3.0f };
                         if (r == 1) node.enabled = ! node.enabled;
                         if (r == 2) node.locked = ! node.locked;
                         if (r == 3) node.cutDb = juce::jlimit (0.0f, 12.0f, rba::resonance::Analyzer::softCut (node.excessDb));
                         if (r == 4) safe->nodes.erase (safe->nodes.begin() + index);
                         if (r >= 10 && r < 14) node.widthOct = w[r - 10];
                         if (r == 6) { safe->askFrequency (index); return; }
                         safe->processor.setNodes (safe->nodes);
                     });
}

void MatteScreen::askFrequency (int index)
{
    auto* w = new juce::AlertWindow ("Frequency", "Type the frequency in Hz (for example 3150 or 3.15k)", juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("hz", juce::String (juce::roundToInt (nodes[(size_t) index].hz)));
    w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create (
        [safe = juce::Component::SafePointer<MatteScreen> (this), w, index] (int r)
        {
            if (safe == nullptr || r != 1 || index >= (int) safe->nodes.size()) return;
            auto text = w->getTextEditorContents ("hz").trim().toLowerCase().removeCharacters (" hz");
            float hz = text.getFloatValue();
            if (text.endsWithChar ('k')) hz *= 1000.0f;
            if (hz < 20.0f || hz > 20000.0f) return;
            safe->nodes[(size_t) index].hz = hz;
            safe->processor.setNodes (safe->nodes);
        }), true);
}

void MatteScreen::addNodeAt (juce::Point<float> p)
{
    if ((int) nodes.size() >= rba::resonance::LearnMap::maxNodes || ! plot.contains (p))
        return;
    rba::resonance::Node n;
    n.hz = juce::jlimit (20.0f, 20000.0f, hzForX (p.x));
    const float base = plot.getY() + 40.0f;
    n.cutDb = juce::jlimit (1.0f, cutRange, (p.y - base) / (plot.getHeight() * 0.42f) * cutRange);
    if (n.cutDb < 1.5f) n.cutDb = 3.0f;
    n.excessDb = 0.0f;          // set by hand: no learned excess behind it
    n.widthOct = 1.0f / 6.0f;
    n.enabled = true;
    n.locked = true;            // a node you placed survives Relearn
    nodes.push_back (n);
    processor.setNodes (nodes);
}

void MatteScreen::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (nodeAt (e.position) < 0 && handleAt (e.position) < 0)
        addNodeAt (e.position);
}

void MatteScreen::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int n = nodeAt (e.position);
    if (n < 0) { juce::Component::mouseWheelMove (e, w); return; }
    auto& node = nodes[(size_t) n];
    node.widthOct = juce::jlimit (1.0f / 24.0f, 2.0f, node.widthOct * (w.deltaY > 0.0f ? 1.12f : 1.0f / 1.12f));
    processor.setNodes (nodes);
    repaint();
}

void MatteScreen::showScreenMenu()
{
    juce::PopupMenu m;
    bool anyOff = false;
    for (auto& n : nodes) anyOff |= ! n.enabled;
    const auto where = getMouseXYRelative().toFloat();
    m.addItem (3, "Add a resonance here (" + hzText (hzForX (where.x)) + "Hz)",
               (int) nodes.size() < rba::resonance::LearnMap::maxNodes && plot.contains (where));
    m.addItem (1, "Switch all resonances on", anyOff);
    m.addItem (2, "Clear the map", ! nodes.empty());
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(),
                     [safe = juce::Component::SafePointer<MatteScreen> (this), where] (int r)
                     {
                         if (safe == nullptr) return;
                         if (r == 3) safe->addNodeAt (where);
                         if (r == 1) { for (auto& n : safe->nodes) n.enabled = true; safe->processor.setNodes (safe->nodes); }
                         if (r == 2) safe->processor.clearNodes();
                     });
}
