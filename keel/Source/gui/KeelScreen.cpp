#include "KeelScreen.h"

namespace
{
    namespace C = Obsidian::Colours;
    constexpr float minHz = 20.0f, maxHz = 400.0f;
    constexpr float topDb = -6.0f, floorDb = -84.0f;
    constexpr int gridPoints = 320;
    constexpr int fftSize = 8192;
    constexpr int historyLength = 180;   // 3 s at 60 Hz
    constexpr float historyRange = 12.0f;
}

KeelScreen::KeelScreen (KeelProcessor& p) : processor (p)
{
    kickAnalyzer.setGrid (minHz, maxHz, gridPoints, 1.0f / 4.0f);
    bassAnalyzer.setGrid (minHz, maxHz, gridPoints, 1.0f / 4.0f);
    kickDb.assign (gridPoints, floorDb);
    bassDb.assign (gridPoints, floorDb);
    history.assign (historyLength, 0.0f);
    setOpaque (false);
}

void KeelScreen::resized()
{
    auto r = getLocalBounds().toFloat().reduced (14.0f, 12.0f);
    strip = r.removeFromBottom (54.0f);
    r.removeFromBottom (8.0f);
    plot = r.withTrimmedTop (26.0f);
}

float KeelScreen::xForHz (float hz) const
{
    return plot.getX() + plot.getWidth() * std::log (juce::jlimit (minHz, maxHz, hz) / minHz) / std::log (maxHz / minHz);
}

float KeelScreen::heightForDb (float db, float half) const
{
    return half * juce::jlimit (0.0f, 1.0f, (db - floorDb) / (topDb - floorDb));
}

void KeelScreen::poll()
{
    // Spectra every other frame (30 Hz); bands and history every frame.
    if ((frame++ & 1) == 0)
    {
        lastSum = processor.readSum (&kickSamples, &bassSamples, fftSize);
        if (lastSum.valid && (int) kickSamples.size() == fftSize)
        {
            const double fs = juce::jmax (1.0, processor.getSampleRate());
            kickAnalyzer.update (kickSamples.data(), fftSize, 0, fs);
            bassAnalyzer.update (bassSamples.data(), fftSize, 0, fs);
            kickDb = kickAnalyzer.decibels();
            bassDb = bassAnalyzer.decibels();
            haveSpectrum = true;
        }
        else
        {
            // Unlinked: let the curves fall away.
            for (auto* v : { &kickDb, &bassDb })
                for (auto& d : *v) d = juce::jmax (floorDb, d - 2.0f);
        }
    }

    // The bass's carve, wherever it runs (this instance or the partner).
    float deepest = 0.0f;
    bandCut.fill (0.0f);
    processor.getEngine().link().forEachInPair (processor.pair(), KeelLink::bass, [&] (const KeelLink::Slot& s)
    {
        for (int b = 0; b < KeelLink::numBands; ++b)
        {
            bandCut[(size_t) b] = juce::jmax (bandCut[(size_t) b], s.bandCutDb[(size_t) b].load());
            deepest = juce::jmax (deepest, bandCut[(size_t) b]);
        }
    });
    history[(size_t) historyPos] = deepest;
    historyPos = (historyPos + 1) % historyLength;
    repaint();
}

juce::Path KeelScreen::halfPath (const std::vector<float>& db, bool up) const
{
    const float mid = plot.getCentreY(), half = plot.getHeight() * 0.5f - 4.0f;
    std::vector<juce::Point<float>> pts;
    pts.reserve (db.size());
    const auto& freqs = kickAnalyzer.frequencies();
    for (size_t i = 0; i < db.size(); ++i)
    {
        const float h = heightForDb (db[i], half);
        pts.push_back ({ xForHz (freqs[i]), up ? mid - h : mid + h });
    }
    return Obsidian::Analyzer::smoothPath (pts);
}

void KeelScreen::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    g.setColour (C::screen);
    g.fillRoundedRectangle (area, 8.0f);

    const float mid = plot.getCentreY();
    const auto& freqs = kickAnalyzer.frequencies();

    // Grid: frequencies, the centre line.
    g.setFont (Obsidian::mono (10.5f));
    for (float hz : { 30.0f, 40.0f, 50.0f, 60.0f, 80.0f, 100.0f, 150.0f, 200.0f, 300.0f })
    {
        const float x = xForHz (hz);
        g.setColour (C::line.withAlpha (0.55f));
        g.drawVerticalLine ((int) x, plot.getY(), plot.getBottom());
        g.setColour (C::faint);
        g.drawText (juce::String (juce::roundToInt (hz)), juce::Rectangle<float> (x - 20.0f, plot.getBottom() + 1.0f, 40.0f, 12.0f),
                    juce::Justification::centred, false);
    }
    g.setColour (C::line);
    g.drawHorizontalLine ((int) mid, plot.getX(), plot.getRight());

    // Labels.
    g.setColour (Theme::kick.withAlpha (0.9f));
    Obsidian::drawTracked (g, "KICK", { plot.getX() + 6.0f, plot.getY() + 4.0f, 80.0f, 14.0f }, Obsidian::semi (10.0f), 0.24f, juce::Justification::centredLeft);
    g.setColour (Theme::bass.withAlpha (0.9f));
    Obsidian::drawTracked (g, "BASS", { plot.getX() + 6.0f, plot.getBottom() - 18.0f, 80.0f, 14.0f }, Obsidian::semi (10.0f), 0.24f, juce::Justification::centredLeft);

    // Crossover: who owns the sub.
    {
        const auto p = processor.currentParams();
        const float x = xForHz (p.crossoverHz);
        const int owner = p.subOwner;
        auto sub = juce::Rectangle<float> (plot.getX(), plot.getY(), x - plot.getX(), plot.getHeight());
        if (owner != 1)
        {
            // Shade the half of the sub that steps back.
            auto backHalf = owner == 0 ? sub.withTop (mid) : sub.withBottom (mid);
            g.setColour (juce::Colours::black.withAlpha (0.35f));
            g.fillRect (backHalf);
        }
        g.setColour (C::muted.withAlpha (0.6f));
        const float dashes[] = { 4.0f, 4.0f };
        g.drawDashedLine ({ x, plot.getY(), x, plot.getBottom() }, dashes, 2, 1.2f);
        g.setColour (C::muted);
        g.setFont (Obsidian::semi (10.0f));
        const juce::String who = owner == 0 ? "SUB: KICK" : (owner == 2 ? "SUB: BASS" : "SUB: SHARED");
        g.drawText (who + "  " + juce::String (juce::roundToInt (p.crossoverHz)) + " Hz",
                    juce::Rectangle<float> (x + 6.0f, plot.getY() + 4.0f, 140.0f, 14.0f), juce::Justification::centredLeft, false);
    }

    if (haveSpectrum)
    {
        // Overlap glow: where both are strong, a soft band around the centre line, as tall as the weaker of the two.
        {
            const float half = plot.getHeight() * 0.5f - 4.0f;
            std::vector<juce::Point<float>> upper, lower;
            for (size_t i = 0; i < freqs.size(); ++i)
            {
                const float k = heightForDb (kickDb[i], 1.0f), b = heightForDb (bassDb[i], 1.0f);
                const float overlap = juce::jmax (0.0f, juce::jmin (k, b) - 0.2f) / 0.8f;
                const float x = xForHz (freqs[i]);
                upper.push_back ({ x, mid - half * overlap });
                lower.push_back ({ x, mid + half * overlap });
            }
            std::reverse (lower.begin(), lower.end());
            juce::Path region;
            region.startNewSubPath (upper.front());
            for (auto& pt : upper) region.lineTo (pt);
            for (auto& pt : lower) region.lineTo (pt);
            region.closeSubPath();
            g.setColour (C::accent.withAlpha (0.16f));
            g.fillPath (region);
        }

        // Kick (up) and bass (down): filled from the centre line, bright edge.
        for (int which = 0; which < 2; ++which)
        {
            const bool up = which == 0;
            const auto& db = up ? kickDb : bassDb;
            const auto colour = up ? Theme::kick : Theme::bass;
            auto edge = halfPath (db, up);
            juce::Path fill (edge);
            fill.lineTo (plot.getRight(), mid);
            fill.lineTo (plot.getX(), mid);
            fill.closeSubPath();
            g.setGradientFill (juce::ColourGradient (colour.withAlpha (0.30f), 0.0f, up ? plot.getY() : plot.getBottom(),
                                                     colour.withAlpha (0.04f), 0.0f, mid, false));
            g.fillPath (fill);
            Obsidian::strokeGlow (g, edge, colour, 1.6f, 5.0f);
        }
    }
    else
    {
        g.setColour (C::faint);
        g.setFont (Obsidian::medium (13.0f));
        g.drawText (processor.getEngine().isLinked() || processor.getEngine().numPartners() > 0 ? "Press play to see the kick and the bass together"
                                                                                                 : "Put Keel on the kick and on the bass, same pair, and press play",
                    plot, juce::Justification::centred, false);
    }

    // Carve: the room made in the bass at each band (bars hanging from the centre line).
    {
        const float half = plot.getHeight() * 0.5f - 4.0f;
        for (int b = 0; b < KeelLink::numBands; ++b)
        {
            const float cut = bandCut[(size_t) b];
            if (cut < 0.1f) continue;
            const float x = xForHz (KeelEngine::bandHz (b));
            const float h = half * 0.85f * juce::jlimit (0.0f, 1.0f, cut / KeelEngine::maxCarveDb);
            auto bar = juce::Rectangle<float> (x - 5.0f, mid + 1.0f, 10.0f, h);
            g.setGradientFill (juce::ColourGradient (C::accent.withAlpha (0.85f), x, mid, C::accent.withAlpha (0.15f), x, mid + h, false));
            g.fillRoundedRectangle (bar, 2.5f);
        }
    }

    // History strip: carve depth over the last 3 s.
    {
        g.setColour (C::well);
        g.fillRoundedRectangle (strip, 5.0f);
        g.setColour (C::muted);
        Obsidian::drawTracked (g, "ROOM MADE", strip.reduced (10.0f, 4.0f).removeFromTop (12.0f), Obsidian::semi (9.0f), 0.22f, juce::Justification::centredLeft);
        float maxCut = 0.0f;
        for (auto v : history) maxCut = juce::jmax (maxCut, v);
        g.setColour (C::faint);
        g.setFont (Obsidian::mono (10.0f));
        g.drawText (maxCut > 0.05f ? "-" + juce::String (maxCut, 1) + " dB" : juce::String ("--"), strip.reduced (10.0f, 4.0f).removeFromTop (12.0f),
                    juce::Justification::centredRight, false);

        const auto lane = strip.reduced (10.0f, 6.0f).withTrimmedTop (14.0f);
        juce::Path p;
        p.startNewSubPath (lane.getX(), lane.getY());
        for (int i = 0; i < historyLength; ++i)
        {
            const float v = history[(size_t) ((historyPos + i) % historyLength)];
            const float x = lane.getX() + lane.getWidth() * (float) i / (float) (historyLength - 1);
            p.lineTo (x, lane.getY() + lane.getHeight() * juce::jlimit (0.0f, 1.0f, v / historyRange));
        }
        p.lineTo (lane.getRight(), lane.getY());
        p.closeSubPath();
        g.setGradientFill (juce::ColourGradient (C::accent.withAlpha (0.7f), 0.0f, lane.getY(), C::accent.withAlpha (0.1f), 0.0f, lane.getBottom(), false));
        g.fillPath (p);
    }
}
