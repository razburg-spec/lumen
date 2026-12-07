#include "VelumScreen.h"
#include "../Parameters.h"

using namespace Obsidian;

namespace
{
    constexpr float eventHeight = 46.0f;
    constexpr float cutScale = 24.0f;   // dB shown by the reduction curve's full height

    // Response of one band's cut: H = 1 - (1 - g) * BP(f) (the engine's "y = x - (1-g) bp(x)").
    std::complex<double> bandResponse (double f, double fc, double oct, double gain, double sr)
    {
        const double w0 = 2.0 * juce::MathConstants<double>::pi * juce::jlimit (10.0, sr * 0.49, fc) / sr;
        const double sw = std::sin (w0);
        const double alpha = sw * std::sinh (std::log (2.0) / 2.0 * oct * w0 / sw);
        const double a0 = 1.0 + alpha;
        const double b0 = alpha / a0, b2 = -alpha / a0, a1 = -2.0 * std::cos (w0) / a0, a2 = (1.0 - alpha) / a0;
        const double w = 2.0 * juce::MathConstants<double>::pi * juce::jmin (f, sr * 0.499) / sr;
        const std::complex<double> z1 = std::polar (1.0, -w), z2 = std::polar (1.0, -2.0 * w);
        const auto bp = (b0 + b2 * z2) / (1.0 + a1 * z1 + a2 * z2);
        return 1.0 - (1.0 - gain) * bp;
    }
}

VelumScreen::VelumScreen (VelumEngine& e, juce::AudioProcessorValueTreeState& s, std::function<double()> sr)
    : engine (e), state (s), sampleRate (std::move (sr))
{
    pre.setGrid (fLow, fHigh, 720);
    post.setGrid (fLow, fHigh, 720);
    setOpaque (true);
}

void VelumScreen::resized() {}

juce::Rectangle<float> VelumScreen::graphArea() const
{
    return getLocalBounds().toFloat().withTrimmedBottom (eventHeight);
}

juce::Rectangle<float> VelumScreen::eventArea() const
{
    return getLocalBounds().toFloat().removeFromBottom (eventHeight);
}

float VelumScreen::xFor (float hz) const
{
    const auto g = graphArea();
    return g.getX() + g.getWidth() * std::log (hz / fLow) / std::log (fHigh / fLow);
}

float VelumScreen::hzFor (float x) const
{
    const auto g = graphArea();
    return fLow * std::pow (fHigh / fLow, juce::jlimit (0.0f, 1.0f, (x - g.getX()) / g.getWidth()));
}

float VelumScreen::yForDb (float db) const
{
    const auto g = graphArea();
    return juce::jmap (juce::jlimit (-96.0f, 0.0f, db), -96.0f, 0.0f, g.getBottom(), g.getY() + 30.0f);
}

float VelumScreen::yForCut (float cut) const
{
    const auto g = graphArea();
    return g.getY() + 44.0f + juce::jlimit (0.0f, cutScale, cut) / cutScale * (g.getHeight() - 90.0f);
}

float VelumScreen::cutForY (float y) const
{
    const auto g = graphArea();
    return juce::jlimit (0.0f, cutScale, (y - g.getY() - 44.0f) / (g.getHeight() - 90.0f) * cutScale);
}

int VelumScreen::mode() const
{
    return juce::roundToInt (state.getRawParameterValue (ParamID::mode)->load());
}

void VelumScreen::refresh()
{
    const double sr = juce::jmax (8000.0, sampleRate());
    const int w = engine.meters.scopeWrite.load (std::memory_order_acquire);
    pre.update (engine.meters.pre.data(), VelumEngine::Meters::scopeSize, w, sr);
    post.update (engine.meters.post.data(), VelumEngine::Meters::scopeSize, w, sr);
    for (int b = 0; b < VelumEngine::maxBands; ++b)
    {
        const float target = engine.meters.bandGrDb[(size_t) b].load();
        auto& s = shownCut[(size_t) b];
        s += (target - s) * (target > s ? 0.7f : 0.2f);
    }
    repaint();
}

juce::StringArray VelumScreen::paramsForNode (int index) const
{
    const int m = mode();
    if (m == 0) return { ParamID::singleFreq, ParamID::singleWidth, ParamID::singleRange };
    if (m == 1) return index == 0 ? juce::StringArray { ParamID::shFreq, ParamID::shWidth, ParamID::shRange }
                                  : juce::StringArray { ParamID::sFreq, ParamID::sWidth, ParamID::sRange };
    const auto ns = nodes();
    return { ParamID::senseShift (index < (int) ns.size() ? ns[(size_t) index].band : index) };   // Sense: only the position (the depth comes from Learn and Range)
}

std::vector<VelumScreen::Node> VelumScreen::nodes() const
{
    std::vector<Node> out;
    const int n = engine.meters.numBands.load();
    const int m = mode();
    for (int b = 0; b < n; ++b)
    {
        Node node;
        node.freq = engine.meters.bandFreq[(size_t) b].load();
        node.oct = engine.meters.bandOct[(size_t) b].load();
        if (node.freq <= 0.0f) continue;
        node.cut = shownCut[(size_t) b];
        // In Single / Dual the node sits at the band's Range (the deepest it may cut), so it can be dragged.
        float rangeDb = node.cut;
        if (m < 2)
        {
            const auto ids = paramsForNode (b);
            rangeDb = state.getRawParameterValue (ids[2])->load();
            node.freq = state.getRawParameterValue (ids[0])->load();
        }
        node.name = m == 1 ? (b == 0 ? "Sh" : "S") : VelumEngine::bandName (node.freq);
        node.pos = { xFor (node.freq), yForCut (m < 2 ? rangeDb : node.cut) };
        node.band = b;
        node.solo = state.getRawParameterValue (ParamID::solo (b))->load() > 0.5f;
        node.off = m > 0 && state.getRawParameterValue (ParamID::bypass (b))->load() > 0.5f;
        out.push_back (node);
    }
    return out;
}

int VelumScreen::nodeAt (juce::Point<float> p) const
{
    return anyNodeAt (p);
}

int VelumScreen::anyNodeAt (juce::Point<float> p) const
{
    const auto ns = nodes();
    for (int i = 0; i < (int) ns.size(); ++i)
        if (ns[(size_t) i].pos.getDistanceFrom (p) < 16.0f) return i;
    return -1;
}

void VelumScreen::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const auto graph = graphArea();
    const double sr = juce::jmax (8000.0, sampleRate());

    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff09090d), 0.0f, 0.0f, juce::Colour (0xff120d14), 0.0f, bounds.getBottom(), false));
    g.fillAll();

    // Grid.
    g.setFont (medium (10.0f));
    for (float f : { 1000.0f, 2000.0f, 3000.0f, 5000.0f, 7000.0f, 10000.0f, 15000.0f })
    {
        const float x = xFor (f);
        g.setColour (juce::Colour (0x10ffffff));
        g.drawVerticalLine (juce::roundToInt (x), graph.getY(), graph.getBottom());
        g.setColour (Colours::muted.withAlpha (0.8f));
        g.drawText (juce::String (juce::roundToInt (f / 1000.0f)) + "k", juce::Rectangle<float> (x + 4.0f, graph.getBottom() - 16.0f, 40.0f, 14.0f),
                    juce::Justification::centredLeft, false);
    }
    for (float c : { 6.0f, 12.0f, 18.0f })
    {
        g.setColour (juce::Colour (0x0affffff));
        g.drawHorizontalLine (juce::roundToInt (yForCut (c)), graph.getX(), graph.getRight());
        g.setColour (Colours::faint.withAlpha (0.7f));
        g.drawText ("-" + juce::String (juce::roundToInt (c)), juce::Rectangle<float> (graph.getRight() - 30.0f, yForCut (c) - 13.0f, 26.0f, 12.0f),
                    juce::Justification::centredRight, false);
    }

    // Spectrum: input (grey) and output (rose), Catmull-Rom curves on a fine grid.
    auto curve = [&] (const Analyzer& a, bool close)
    {
        std::vector<juce::Point<float>> pts;
        const auto& f = a.frequencies();
        const auto& d = a.decibels();
        pts.reserve (f.size());
        for (size_t i = 0; i < f.size(); ++i)
            pts.push_back ({ xFor (f[i]), yForDb (d[i]) });
        auto p = Analyzer::smoothPath (pts);
        if (close)
        {
            p.lineTo (graph.getRight(), graph.getBottom());
            p.lineTo (graph.getX(), graph.getBottom());
            p.closeSubPath();
        }
        return p;
    };
    {
        g.setColour (juce::Colour (0x22a0a4b0));
        g.fillPath (curve (pre, true));
        g.setColour (juce::Colour (0x55a0a4b0));
        g.strokePath (curve (pre, false), juce::PathStrokeType (1.2f, juce::PathStrokeType::curved));
        g.setGradientFill (juce::ColourGradient (Colours::accent.withAlpha (0.28f), 0.0f, graph.getY() + 40.0f,
                                                 Colours::accent.withAlpha (0.04f), 0.0f, graph.getBottom(), false));
        g.fillPath (curve (post, true));
        g.setColour (Colours::accent.withAlpha (0.85f));
        g.strokePath (curve (post, false), juce::PathStrokeType (1.5f, juce::PathStrokeType::curved));
    }

    // Reduction curve: the real combined response of the bands right now.
    const auto ns = nodes();
    {
        const int n = engine.meters.numBands.load();
        std::vector<juce::Point<float>> pts;
        for (float x = graph.getX(); x <= graph.getRight() + 0.01f; x += 1.5f)
        {
            const double f = hzFor (x);
            std::complex<double> h (1.0, 0.0);
            for (int b = 0; b < n; ++b)
            {
                const float fc = engine.meters.bandFreq[(size_t) b].load();
                if (fc <= 0.0f) continue;
                h *= bandResponse (f, fc, engine.meters.bandOct[(size_t) b].load(), juce::Decibels::decibelsToGain (-shownCut[(size_t) b]), sr);
            }
            pts.push_back ({ x, yForCut ((float) -juce::Decibels::gainToDecibels (std::abs (h), -60.0)) });
        }
        strokeGlow (g, Analyzer::smoothPath (pts), juce::Colour (0xffffd2dc), 2.0f, 7.0f);
    }

    // Band nodes.
    for (int i = 0; i < (int) ns.size(); ++i)
    {
        const auto& nd = ns[(size_t) i];
        const bool hot = i == hover || i == dragging;
        const float r = hot ? 10.0f : 8.0f;
        g.setColour (Colours::screen);
        g.fillEllipse (juce::Rectangle<float> (r * 2, r * 2).withCentre (nd.pos));
        juce::Path ring;
        ring.addEllipse (juce::Rectangle<float> (r * 2, r * 2).withCentre (nd.pos));
        if (nd.off)
        {
            g.setColour (Colours::faint);
            g.strokePath (ring, juce::PathStrokeType (1.6f));
        }
        else
        {
            if (nd.solo)
            {
                g.setColour (Colours::accent.withAlpha (0.55f));
                g.fillEllipse (juce::Rectangle<float> (r * 2, r * 2).withCentre (nd.pos).reduced (3.0f));
            }
            strokeGlow (g, ring, Colours::accent, 2.2f, hot || nd.solo ? 8.0f : 5.0f);
        }
        auto label = juce::Rectangle<float> (120.0f, 16.0f).withCentre (nd.pos.translated (0.0f, 24.0f));
        g.setColour (nd.off ? Colours::faint : Colours::accent);
        g.setFont (semi (12.5f));
        g.drawText (nd.name + (nd.off ? "  OFF" : (nd.solo ? "  SOLO" : "")), label, juce::Justification::centred, false);
        g.setColour (nd.off ? Colours::faint : Colours::text);
        g.setFont (medium (11.0f));
        const juce::String hz = nd.freq >= 10000.0f ? juce::String (nd.freq / 1000.0f, 1) + "k" : juce::String (nd.freq / 1000.0f, 2) + "k";
        g.drawText (hz + "  -" + juce::String (nd.cut, 1) + " dB", label.translated (0.0f, 15.0f), juce::Justification::centred, false);
    }

    // Status tag.
    {
        const int m = mode();
        juce::String tag = Choices::modes()[m].toUpperCase();
        const int ls = engine.learnState.load();
        if (m == 2)
        {
            if (ls == VelumEngine::learnListening) tag << juce::String::fromUTF8 ("  \xc2\xb7  LEARNING ") << juce::roundToInt (engine.learnProgress.load() * 100.0f) << "%";
            else if (engine.mapValid.load()) tag << juce::String::fromUTF8 ("  \xc2\xb7  LEARNED ") << engine.meters.numBands.load() << (engine.meters.numBands.load() == 1 ? " BAND" : " BANDS");
            else tag << juce::String::fromUTF8 ("  \xc2\xb7  PLAY THE VOCAL TO LEARN");
        }
        g.setColour (Colours::accent);
        drawTracked (g, tag, juce::Rectangle<float> (graph.getX() + 16.0f, graph.getY() + 12.0f, 520.0f, 16.0f), semi (11.5f), 0.16f, juce::Justification::centredLeft);
        if (m == 2 && ls == VelumEngine::learnListening)
        {
            auto bar = juce::Rectangle<float> (graph.getX() + 16.0f, graph.getY() + 32.0f, 200.0f, 2.0f);
            g.setColour (Colours::accentDeep);
            g.fillRect (bar);
            g.setColour (Colours::accent);
            g.fillRect (bar.withWidth (bar.getWidth() * engine.learnProgress.load()));
        }
        if (m == 2 && ls == VelumEngine::learnFailed)
        {
            g.setColour (Colours::warning);
            g.setFont (medium (12.0f));
            g.drawText ("No sibilance heard yet. Play a part with S and Sh sounds and press Learn.",
                        juce::Rectangle<float> (graph.getX() + 16.0f, graph.getY() + 30.0f, 560.0f, 16.0f), juce::Justification::centredLeft, false);
        }
    }

    // Sibilance events (newest on the right).
    {
        const auto ev = eventArea();
        g.setColour (juce::Colour (0x66000000));
        g.fillRect (ev);
        g.setColour (juce::Colour (0x14ffffff));
        g.drawHorizontalLine (juce::roundToInt (ev.getY()), ev.getX(), ev.getRight());
        const int w = engine.meters.eventWrite.load (std::memory_order_acquire);
        const float barW = 3.0f, gap = 1.5f;
        const int count = juce::jmin (VelumEngine::Meters::eventCount, (int) ((ev.getWidth() - 24.0f) / (barW + gap)));
        for (int i = 0; i < count; ++i)
        {
            const int idx = (w - 1 - i + VelumEngine::Meters::eventCount * 2) % VelumEngine::Meters::eventCount;
            const float v = engine.meters.events[(size_t) idx].load (std::memory_order_relaxed);
            if (v < 0.3f) continue;
            const float h = juce::jlimit (2.0f, ev.getHeight() - 14.0f, v / 12.0f * (ev.getHeight() - 14.0f));
            const float x = ev.getRight() - 12.0f - (float) (i + 1) * (barW + gap);
            g.setColour (Colours::accent.withAlpha (0.45f + 0.55f * juce::jmin (1.0f, v / 12.0f)));
            g.fillRoundedRectangle (juce::Rectangle<float> (x, ev.getBottom() - 6.0f - h, barW, h), 1.0f);
        }
        // The label sits on its own dark tag so the bars never run through it.
        const auto tagArea = ev.withTrimmedLeft (8.0f).withTrimmedTop (3.0f).withHeight (16.0f).withWidth (150.0f);
        g.setColour (juce::Colour (0xe0100c12));
        g.fillRoundedRectangle (tagArea, 3.0f);
        g.setColour (Colours::muted);
        drawTracked (g, "SIBILANCE EVENTS", tagArea.withTrimmedLeft (6.0f), semi (9.0f), 0.12f, juce::Justification::centredLeft);
    }

    // Glass: a faint diagonal sheen and an inner edge.
    {
        juce::Path sheen;
        sheen.addTriangle (bounds.getX(), bounds.getY(), bounds.getX() + bounds.getWidth() * 0.55f, bounds.getY(), bounds.getX(), bounds.getBottom());
        g.setColour (juce::Colours::white.withAlpha (0.025f));
        g.fillPath (sheen);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.drawRect (bounds, 1.0f);
    }
}

void VelumScreen::mouseMove (const juce::MouseEvent& e)
{
    const int h = nodeAt (e.position);
    if (h != hover) { hover = h; repaint(); }
    setMouseCursor (h >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
}

void VelumScreen::mouseExit (const juce::MouseEvent&) { hover = -1; repaint(); }

void VelumScreen::toggleBandParam (const juce::String& id)
{
    auto* p = state.getParameter (id);
    p->beginChangeGesture();
    p->setValueNotifyingHost (p->getValue() > 0.5f ? 0.0f : 1.0f);
    p->endChangeGesture();
    repaint();
}

void VelumScreen::mouseDown (const juce::MouseEvent& e)
{
    // Right-click (or Alt-click) a node: Solo / Bypass for that band.
    if (e.mods.isPopupMenu() || e.mods.isAltDown())
    {
        const int i = anyNodeAt (e.position);
        if (i < 0) return;
        const auto nd = nodes()[(size_t) i];
        if (e.mods.isAltDown() && ! e.mods.isPopupMenu())
        {
            toggleBandParam (ParamID::solo (nd.band));
            return;
        }
        juce::PopupMenu menu;
        menu.addItem (1, "Solo " + nd.name, true, nd.solo);
        if (mode() > 0)
            menu.addItem (2, "Bypass " + nd.name, true, nd.off);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(),
                            [safe = juce::Component::SafePointer<VelumScreen> (this), b = nd.band] (int r)
                            {
                                if (safe == nullptr || r == 0) return;
                                safe->toggleBandParam (r == 1 ? ParamID::solo (b) : ParamID::bypass (b));
                            });
        return;
    }
    dragging = nodeAt (e.position);
    if (dragging >= 0)
        for (auto& id : paramsForNode (dragging))
            if (id != ParamID::singleWidth && id != ParamID::shWidth && id != ParamID::sWidth)
                state.getParameter (id)->beginChangeGesture();
}

void VelumScreen::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging < 0) return;
    const auto ids = paramsForNode (dragging);
    auto set = [this] (const juce::String& id, float plain)
    {
        auto* p = state.getParameter (id);
        p->setValueNotifyingHost (p->convertTo0to1 (plain));
    };
    if (mode() == 2)
    {
        // Sense: move the learned band left / right (stored as a shift from where Learn put it).
        const auto map = engine.mapValid.load() ? engine.map() : VelumEngine::defaultMap();
        const auto band = nodes()[(size_t) dragging].band;
        if (band < map.numBands)
            set (ids[0], 12.0f * std::log2 (hzFor (e.position.x) / map.bands[(size_t) band].freq));
        return;
    }
    set (ids[0], hzFor (e.position.x));
    set (ids[2], cutForY (e.position.y));
}

void VelumScreen::mouseUp (const juce::MouseEvent&)
{
    if (dragging >= 0)
        for (auto& id : paramsForNode (dragging))
            if (id != ParamID::singleWidth && id != ParamID::shWidth && id != ParamID::sWidth)
                state.getParameter (id)->endChangeGesture();
    dragging = -1;
}

void VelumScreen::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int i = nodeAt (e.position);
    if (i < 0 || mode() == 2) return;
    auto* p = state.getParameter (paramsForNode (i)[1]);
    p->beginChangeGesture();
    p->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, p->getValue() + w.deltaY * 0.15f));
    p->endChangeGesture();
}

void VelumScreen::mouseDoubleClick (const juce::MouseEvent& e)
{
    // Sense: double-click a node to put the band back where Learn placed it.
    const int i = mode() == 2 ? nodeAt (e.position) : -1;
    if (i < 0) return;
    auto* p = state.getParameter (ParamID::senseShift (nodes()[(size_t) i].band));
    p->beginChangeGesture();
    p->setValueNotifyingHost (p->getDefaultValue());
    p->endChangeGesture();
}
