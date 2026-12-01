#include "Display.h"
#include <cstring>
#include <iterator>
#include "../Parameters.h"

namespace
{
    constexpr float minDb = -60.0f, maxDb = 6.0f;

    // Beats per delay division, in the order of the delayDivision choices.
    constexpr float divisionBeats[] = { 1.0f / 16.0f, 1.0f / 8.0f, 1.0f / 6.0f, 1.0f / 4.0f, 3.0f / 8.0f, 1.0f / 3.0f,
                                        1.0f / 2.0f, 3.0f / 4.0f, 2.0f / 3.0f, 1.0f, 1.5f, 2.0f, 3.0f, 4.0f, 8.0f, 16.0f };
    constexpr float displayBpm = 120.0f;

    juce::String timeLabel (float seconds)
    {
        if (seconds < 1.0f)
            return juce::String (juce::roundToInt (seconds * 1000.0f)) + " ms";
        const bool whole = std::abs (seconds - std::round (seconds)) < 0.001f;
        return juce::String (seconds, whole ? 0 : 1) + " s";
    }
}

Display::Display (APVTS& s, LevelScope& scope) : state (s), levels (scope)
{
    for (auto* p : state.processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
            watched.push_back (state.getRawParameterValue (ranged->paramID));
    lastValues.assign (watched.size(), std::numeric_limits<float>::quiet_NaN());

    history.assign ((size_t) (LevelScope::framesPerSecond * 25.0), LevelScope::Frame {});
    levels.pull ([] (const LevelScope::Frame&) {});   // drop anything left from an earlier window
    levels.setListening (true);
}

Display::~Display()
{
    levels.setListening (false);
}

void Display::onScreenRefresh()
{
    const auto now = juce::Time::getMillisecondCounterHiRes();
    const auto seconds = lastTickMs > 0.0 ? (now - lastTickMs) / 1000.0 : 0.0;
    lastTickMs = now;
    advanceLive (juce::jlimit (0.0, 0.1, seconds));
}

void Display::advanceLive (double seconds)
{
    const auto now = juce::Time::getMillisecondCounterHiRes();
    const auto size = (juce::int64) history.size();
    const auto arrived = levels.pull ([this, size] (const LevelScope::Frame& f)
    {
        history[(size_t) (received % size)] = f;
        if (juce::jmax (f.dryDb, f.wetDb) > minDb)
            lastLoud = received;
        ++received;
    });

    // The display runs a few frames behind the newest one, enough to hide how the host hands
    // audio over in blocks, and glides at the real frame rate so the scroll never stutters.
    if (arrived > 0)
    {
        lastArrivalMs = now;
        burst = juce::jmax ((double) arrived, burst * 0.995);
    }
    const auto fps = LevelScope::framesPerSecond;
    const auto target = (double) received - (burst + 2.0);
    const bool flowing = now - lastArrivalMs < 150.0;

    if (clock < 0.0 || std::abs (target - clock) > fps * 0.5)
        clock = target;
    else if (flowing)
        clock += seconds * fps + (target - clock) * juce::jmin (1.0, seconds * 3.0);
    clock = juce::jmin (clock, (double) received);

    // Repaint only while something is (or was just) on screen.
    const auto spanFrames = (double) windowSeconds() * fps;
    const bool shown = clock - (double) lastLoud < spanFrames + fps * 0.1;
    if (shown != liveShown)
        repaint();   // the legend follows too
    else if (shown && ! plotArea.isEmpty())
        repaint (plotArea);
    liveShown = shown;
}

float Display::windowSeconds() const
{
    using namespace ParamID;
    const bool isDelayOn = get (ParamID::delayOn) > 0.5f;
    const bool isShimOn = get (ParamID::shimOn) > 0.5f;
    const bool isRevOn = get (ParamID::revOn) > 0.5f;
    float window = 1.0f;
    if (isRevOn)   window = juce::jmax (window, get (revPreDelay) / 1000.0f + get (revDecay) * 1.05f);
    if (isDelayOn) window = juce::jmax (window, delaySeconds() * 7.5f);
    if (isShimOn)  window = juce::jmax (window, get (shimDecay) * 1.05f);
    // With every engine off the live graph still shows the source, over a few seconds.
    if (! (isDelayOn || isShimOn || isRevOn)) window = 4.0f;
    return juce::jmin (window, 24.0f);
}

void Display::paintLive (juce::Graphics& g, juce::Rectangle<float> plot, float window) const
{
    if (clock < 0.0 || ! liveShown)
        return;

    const auto fps = LevelScope::framesPerSecond;
    const auto spanFrames = (double) window * fps;
    const auto pxPerFrame = (double) plot.getWidth() / spanFrames;
    const auto size = (juce::int64) history.size();
    const auto oldest = juce::jmax ((juce::int64) 0, received - size);

    // Points sit on fixed frame buckets (about 1.5 px each), so the curve keeps its shape as it scrolls.
    const auto bucket = (juce::int64) juce::jmax (1.0, std::floor (spanFrames / ((double) plot.getWidth() / 1.5)));
    const auto first = (juce::int64) std::floor ((clock - spanFrames) / (double) bucket) - 2;
    const auto last = (juce::int64) std::floor (clock / (double) bucket);

    const auto yFor = [&] (float db)
    {
        return juce::jmap (juce::jlimit (minDb - 2.0f, maxDb, db), minDb, maxDb, plot.getBottom(), plot.getY());
    };

    juce::Path dryLine, wetLine;
    juce::Point<float> prevDry, prevWet;
    bool started = false;
    for (auto b = first; b <= last; ++b)
    {
        float dry = LevelScope::floorDb, wet = LevelScope::floorDb;
        for (auto i = b * bucket; i < (b + 1) * bucket; ++i)
            if (i >= oldest && i < received && (double) i <= clock)
            {
                const auto& f = history[(size_t) (i % size)];
                dry = juce::jmax (dry, f.dryDb);
                wet = juce::jmax (wet, f.wetDb);
            }

        const auto centre = (double) (b * bucket) + (double) bucket * 0.5;
        const auto x = (float) ((double) plot.getRight() - (clock - centre) * pxPerFrame);
        const juce::Point<float> d { x, yFor (dry) }, w { x, yFor (wet) };
        if (! started)
        {
            dryLine.startNewSubPath (d);
            wetLine.startNewSubPath (w);
            started = true;
        }
        else
        {
            // Through the midpoints: a smooth curve with no corners.
            dryLine.quadraticTo (prevDry, (prevDry + d) * 0.5f);
            wetLine.quadraticTo (prevWet, (prevWet + w) * 0.5f);
        }
        prevDry = d;
        prevWet = w;
    }
    if (! started)
        return;
    dryLine.lineTo (prevDry);
    wetLine.lineTo (prevWet);

    const auto fillUnder = [&] (const juce::Path& line)
    {
        juce::Path fill (line);
        const auto b = line.getBounds();
        fill.lineTo (b.getRight(), plot.getBottom() + 4.0f);
        fill.lineTo (b.getX(), plot.getBottom() + 4.0f);
        fill.closeSubPath();
        return fill;
    };

    // Source: a quiet white veil, so the wet bus reads on top of it.
    g.setGradientFill (juce::ColourGradient (Theme::text.withAlpha (0.10f), 0.0f, plot.getY(),
                                             Theme::text.withAlpha (0.015f), 0.0f, plot.getBottom(), false));
    g.fillPath (fillUnder (dryLine));
    g.setColour (Theme::text.withAlpha (0.32f));
    g.strokePath (dryLine, juce::PathStrokeType (1.1f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Wet: the engines' colour, brighter, with a soft glow.
    const auto wetColour = Theme::reverb.interpolatedWith (Theme::text, 0.15f);
    g.setGradientFill (juce::ColourGradient (wetColour.withAlpha (0.24f), 0.0f, plot.getY(),
                                             wetColour.withAlpha (0.02f), 0.0f, plot.getBottom(), false));
    g.fillPath (fillUnder (wetLine));
    g.setColour (wetColour.withAlpha (0.16f));
    g.strokePath (wetLine, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (wetColour.withAlpha (0.75f));
    g.strokePath (wetLine, juce::PathStrokeType (1.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void Display::poll()
{
    bool changed = false;
    for (size_t i = 0; i < watched.size(); ++i)
    {
        const auto v = watched[i]->load();
        if (! juce::exactlyEqual (v, lastValues[i])) { lastValues[i] = v; changed = true; }
    }
    if (changed)
        repaint();
}

float Display::delaySeconds() const
{
    using namespace ParamID;
    if (get (delaySync) > 0.5f)
    {
        const auto index = juce::jlimit (0, (int) std::size (divisionBeats) - 1, juce::roundToInt (get (delayDivision)));
        return divisionBeats[index] * 60.0f / displayBpm;
    }
    return get (delayTimeMs) / 1000.0f;
}

juce::String Display::delayReadout() const
{
    using namespace ParamID;
    if (get (delaySync) > 0.5f)
        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (state.getParameter (delayDivision)))
            return choice->getCurrentChoiceName();
    return timeLabel (delaySeconds());
}

float Display::reverbLevelAt (float t) const
{
    using namespace ParamID;
    const auto preDelay = get (revPreDelay) / 1000.0f;
    const auto decay = juce::jmax (0.05f, get (revDecay));
    if (t < preDelay)
        return -200.0f;

    const auto tt = t - preDelay;
    const auto mode = juce::roundToInt (get (revMode));   // Hall, Plate, Room, Chamber, Bloom, Cloud
    static constexpr float attackFraction[] = { 0.012f, 0.004f, 0.004f, 0.006f, 0.20f, 0.09f };
    const auto attack = juce::jmax (0.002f, decay * attackFraction[juce::jlimit (0, 5, mode)]);
    const auto attackGain = 1.0f - std::exp (-tt / attack);
    return -60.0f * tt / decay + juce::Decibels::gainToDecibels (attackGain, -200.0f);
}

void Display::paint (juce::Graphics& g)
{
    using namespace ParamID;
    const auto bounds = getLocalBounds().toFloat();
    g.setColour (Theme::display);
    g.fillRoundedRectangle (bounds, 12.0f);
    g.setColour (Theme::line);
    g.drawRoundedRectangle (bounds.reduced (0.5f), 12.0f, 1.0f);

    const bool isDelayOn = get (ParamID::delayOn) > 0.5f;
    const bool isShimOn = get (ParamID::shimOn) > 0.5f;
    const bool isRevOn = get (ParamID::revOn) > 0.5f;

    // Header line: legend on the left, readouts on the right.
    auto content = bounds.reduced (18.0f, 12.0f);
    auto header = content.removeFromTop (18.0f);
    {
        auto legend = header;
        const std::pair<const char*, std::pair<juce::Colour, bool>> items[] = {
            { "DELAY", { Theme::delay, isDelayOn } }, { "SHIMMER", { Theme::shimmer, isShimOn } }, { "REVERB", { Theme::reverb, isRevOn } }
        };
        g.setFont (Theme::caps (10.0f));
        for (auto& [name, info] : items)
        {
            const auto colour = info.second ? info.first : Theme::faint;
            g.setColour (colour);
            g.fillEllipse (legend.removeFromLeft (7.0f).withSizeKeepingCentre (7.0f, 7.0f));
            legend.removeFromLeft (6.0f);
            const auto w = (float) juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), name) + 4.0f;
            g.setColour (info.second ? Theme::muted : Theme::faint);
            g.drawText (name, legend.removeFromLeft (w), juce::Justification::centredLeft, false);
            legend.removeFromLeft (16.0f);
        }

        // The live graph's two lines.
        legend.removeFromLeft (6.0f);
        g.setColour (Theme::line);
        g.fillRect (legend.removeFromLeft (1.0f).withSizeKeepingCentre (1.0f, 10.0f));
        legend.removeFromLeft (16.0f);
        const std::pair<const char*, juce::Colour> live[] = {
            { "SOURCE", Theme::text.withAlpha (0.6f) }, { "WET", Theme::reverb.interpolatedWith (Theme::text, 0.15f) }
        };
        for (auto& [name, colour] : live)
        {
            const auto swatch = legend.removeFromLeft (14.0f).withSizeKeepingCentre (14.0f, 2.0f);
            g.setColour (liveShown ? colour : Theme::faint);
            g.fillRoundedRectangle (swatch, 1.0f);
            legend.removeFromLeft (6.0f);
            const auto w = (float) juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), name) + 4.0f;
            g.setColour (liveShown ? Theme::muted : Theme::faint);
            g.drawText (name, legend.removeFromLeft (w), juce::Justification::centredLeft, false);
            legend.removeFromLeft (16.0f);
        }

        auto readouts = header;
        const auto pitch = [this] (const char* id) { auto v = juce::roundToInt (get (id)); return (v > 0 ? "+" : "") + juce::String (v); };
        const std::pair<juce::String, juce::Colour> values[] = {
            { "RT60 " + timeLabel (get (revDecay)), isRevOn ? Theme::reverb : Theme::faint },
            { "SHIFT " + pitch (shimPitchA) + (std::abs (get (shimPitchB)) < 0.5f ? juce::String() : " / " + pitch (shimPitchB)),
              isShimOn ? Theme::shimmer : Theme::faint },
            { "ECHO " + delayReadout(), isDelayOn ? Theme::delay : Theme::faint },
        };
        g.setFont (Theme::caps (10.5f, 0.08f));
        for (auto& [text, colour] : values)
        {
            const auto w = (float) juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), text) + 4.0f;
            g.setColour (colour);
            g.drawText (text, readouts.removeFromRight (w), juce::Justification::centredRight, false);
            readouts.removeFromRight (18.0f);
        }
    }

    content.removeFromTop (6.0f);
    const auto axis = content.removeFromBottom (16.0f);
    const auto plot = content;

    // Time window that fits the longest active tail.
    const auto echo = delaySeconds();
    const auto feedback = get (delayFreeze) > 0.5f ? 1.0f : juce::jlimit (0.0f, 1.0f, get (delayFeedback) / 100.0f);
    const auto window = windowSeconds();
    plotArea = plot.expanded (2.0f, 8.0f).getSmallestIntegerContainer();

    const auto xFor = [&] (float t) { return plot.getX() + t / window * plot.getWidth(); };
    const auto yFor = [&] (float db) { return juce::jmap (juce::jlimit (minDb, maxDb, db), minDb, maxDb, plot.getBottom(), plot.getY()); };

    // Grid.
    {
        static constexpr float steps[] = { 0.05f, 0.1f, 0.25f, 0.5f, 1.0f, 2.0f, 5.0f };
        float step = 5.0f;
        for (auto s : steps)
            if (window / s <= 8.0f) { step = s; break; }

        g.setFont (Theme::font (10.5f));
        for (float t = 0.0f; t <= window + 0.0001f; t += step)
        {
            const auto x = xFor (t);
            g.setColour (Theme::line.withAlpha (t == 0.0f ? 0.9f : 0.45f));
            g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());
            g.setColour (Theme::faint);
            g.drawText (timeLabel (t), juce::Rectangle<float> (x + 4.0f, axis.getY(), 60.0f, axis.getHeight()),
                        juce::Justification::centredLeft, false);
        }
        for (float db : { 0.0f, -20.0f, -40.0f })
        {
            g.setColour (Theme::line.withAlpha (0.4f));
            g.drawHorizontalLine (juce::roundToInt (yFor (db)), plot.getX(), plot.getRight());
        }
    }

    juce::Graphics::ScopedSaveState clip (g);
    g.reduceClipRegion (plot.expanded (0.0f, 6.0f).toNearestInt());

    // Live source / wet graph, behind the drawn curves.
    paintLive (g, plot, window);

    // Reverb envelope.
    if (isRevOn)
    {
        const auto level = get (revLevel);
        juce::Path envelope;
        envelope.startNewSubPath (plot.getX(), plot.getBottom());
        constexpr int numPoints = 240;
        for (int i = 0; i <= numPoints; ++i)
        {
            const auto t = window * (float) i / (float) numPoints;
            envelope.lineTo (xFor (t), yFor (reverbLevelAt (t) + level - 3.0f));
        }
        juce::Path fill (envelope);
        fill.lineTo (plot.getRight(), plot.getBottom());
        fill.closeSubPath();

        g.setGradientFill (juce::ColourGradient (Theme::reverb.withAlpha (0.32f), 0.0f, plot.getY(),
                                                 Theme::reverb.withAlpha (0.02f), 0.0f, plot.getBottom(), false));
        g.fillPath (fill);
        g.setColour (Theme::reverb.withAlpha (0.9f));
        g.strokePath (envelope, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Early reflections for the rooms that have a distinct first bounce.
        const auto mode = juce::roundToInt (get (revMode));
        if (mode == 0 || mode == 2 || mode == 3)
        {
            juce::Random rng (11 + mode);
            const auto spread = 0.02f + 0.08f * get (revSize) / 100.0f;
            for (int i = 0; i < 9; ++i)
            {
                const auto t = get (revPreDelay) / 1000.0f + rng.nextFloat() * spread;
                const auto x = xFor (t);
                g.setColour (Theme::reverb.withAlpha (0.55f));
                g.drawLine (x, plot.getBottom(), x, yFor (level - 4.0f - rng.nextFloat() * 14.0f), 1.2f);
            }
        }
    }

    // Dry hit.
    g.setColour (Theme::text.withAlpha (0.55f));
    g.drawLine (xFor (0.0f) + 1.0f, plot.getBottom(), xFor (0.0f) + 1.0f, yFor (0.0f), 2.0f);

    // Delay taps.
    if (isDelayOn && echo > 0.0f)
    {
        const auto level = get (delayLevel);
        const bool pingPong = juce::roundToInt (get (delayMode)) == 1;
        for (int n = 1; n < 200; ++n)
        {
            const auto t = echo * (float) n;
            const auto db = level - 2.0f + (feedback > 0.0f ? juce::Decibels::gainToDecibels (std::pow (feedback, (float) (n - 1))) : (n > 1 ? -200.0f : 0.0f));
            if (t > window || db < minDb)
                break;

            const auto x = xFor (t);
            const auto y = yFor (db);
            const auto colour = pingPong && n % 2 == 0 ? Theme::delay.interpolatedWith (Theme::text, 0.35f) : Theme::delay;
            g.setGradientFill (juce::ColourGradient (colour.withAlpha (0.85f), x, y, colour.withAlpha (0.05f), x, plot.getBottom(), false));
            g.fillRect (juce::Rectangle<float> (x - 1.0f, y, 2.0f, plot.getBottom() - y));
            g.setColour (colour.withAlpha (0.25f));
            g.fillEllipse (juce::Rectangle<float> (12.0f, 12.0f).withCentre ({ x, y }));
            g.setColour (colour);
            g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre ({ x, y }));
        }
    }

    // Shimmer: a rising cloud. Each band is one more trip round the loop, an interval higher,
    // fading in later and lasting with the shimmer decay; the Shimmer amount sets how many steps show.
    if (isShimOn)
    {
        juce::Random rng (7);
        const auto amount = get (shimFeedback) / 100.0f;
        const auto decay = get (shimDecay);
        const auto pxPerSemitone = plot.getHeight() / 110.0f;
        const float intervals[] = { get (shimPitchA), get (shimPitchB) };
        const auto steps = 1 + juce::roundToInt (amount * 4.0f);
        const auto loopSeconds = 0.09f + 0.12f * get (shimSize) / 100.0f;

        for (int layer = 0; layer < 2; ++layer)
        {
            const auto interval = intervals[layer];
            if (layer == 1 && std::abs (interval) < 0.5f)
                continue;
            for (int step = 0; step <= steps; ++step)
            {
                const auto start = (float) step * loopSeconds * 2.5f;
                const auto length = juce::jmin (window - start, decay * (0.6f + 0.4f * amount));
                if (length <= 0.05f)
                    continue;
                const auto stepDb = -6.0f - (float) step * (1.0f - amount) * 9.0f - (layer == 1 ? 4.0f : 0.0f)
                                  + (get (shimLevel) + 6.0f) * 0.5f;
                const auto y = yFor (stepDb) - juce::jlimit (-40.0f, 40.0f, interval * (float) step) * pxPerSemitone;
                const auto x0 = xFor (start), x1 = xFor (start + length);
                const auto alpha = juce::jlimit (0.08f, 0.9f, 0.85f - 0.14f * (float) step);
                // Swell in, then fade with the decay.
                juce::ColourGradient grad (Theme::shimmer.withAlpha (0.0f), x0, y, Theme::shimmer.withAlpha (0.0f), x1, y, false);
                grad.addColour (0.18, Theme::shimmer.withAlpha (alpha));
                grad.addColour (0.5, Theme::shimmer.withAlpha (alpha * 0.45f));
                g.setGradientFill (grad);
                g.fillRoundedRectangle (juce::Rectangle<float> (x0, y - 1.5f, x1 - x0, 3.0f), 1.5f);
                for (int sp = 0; sp < 10; ++sp)
                {
                    const auto t = start + rng.nextFloat() * length * 0.7f;
                    const auto sx = xFor (t), sy = y + (rng.nextFloat() - 0.5f) * 10.0f;
                    g.setColour (Theme::shimmer.withAlpha (alpha * 0.5f * (1.0f - (t - start) / length)));
                    g.fillEllipse (juce::Rectangle<float> (2.5f, 2.5f).withCentre ({ sx, sy }));
                }
            }
        }
    }
}
