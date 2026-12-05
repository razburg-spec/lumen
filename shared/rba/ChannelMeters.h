#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "Immersive.h"

// A row of thin level bars, one per speaker channel, labelled underneath (L R C LFE Lss ...).
// Used by the Pro Partner Pack plugins on multichannel buses. The owner calls setLevels() from its
// GUI timer with the linear peaks since the last call; the strip smooths and holds them.
namespace rba
{
    class ChannelMeterStrip : public juce::Component
    {
    public:
        struct Style
        {
            juce::Colour recess { 0xff0d0e10 }, label { 0xffb9b4a8 }, dimLabel { 0xff6f6c66 },
                         low { 0xff5fbf6a }, mid { 0xffe0b84a }, high { 0xffe0563f }, title { 0xffd9d3c4 };
            juce::Font labelFont { juce::FontOptions (9.0f) }, titleFont { juce::FontOptions (10.5f) };
        };

        ChannelMeterStrip() { setInterceptsMouseClicks (false, false); }
        explicit ChannelMeterStrip (const Style& s) : style (s) { setInterceptsMouseClicks (false, false); }

        void setLayout (const immersive::Layout& l)
        {
            layout = l;
            // Display order: by zone (Front, LFE, Surround, Top); the front reads Lw L C R Rw.
            static const int zoneRank[] = { 0, 2, 3, 1 };
            auto frontRank = [] (const juce::String& nm)
            {
                static const char* const frontOrder[] = { "Lw", "L", "C", "R", "Rw" };
                for (int i = 0; i < 5; ++i)
                    if (nm == frontOrder[i])
                        return i;
                return 5;
            };
            for (int c = 0; c < immersive::maxChannels; ++c) order[(size_t) c] = c;
            std::stable_sort (order.begin(), order.begin() + juce::jmax (1, l.numChannels), [&] (int a, int b)
            {
                const int za = zoneRank[l.zone[(size_t) a]], zb = zoneRank[l.zone[(size_t) b]];
                if (za != zb) return za < zb;
                if (l.zone[(size_t) a] == immersive::front) return frontRank (l.names[(size_t) a]) < frontRank (l.names[(size_t) b]);
                return false;
            });
            levels.fill (-60.0f);
            holds.fill (-60.0f);
            repaint();
        }

        // dimmed: channels shown greyed (for example an LFE that passes untouched).
        void setDimmed (int channel, bool dim)
        {
            if (juce::isPositiveAndBelow (channel, immersive::maxChannels) && dimmed[(size_t) channel] != dim)
            {
                dimmed[(size_t) channel] = dim;
                repaint();
            }
        }

        void setTitle (const juce::String& t) { if (t != title) { title = t; repaint(); } }

        void setLevels (const float* peaks, int count)
        {
            for (int c = 0; c < juce::jmin (count, layout.numChannels); ++c)
            {
                const float db = juce::jlimit (-60.0f, 6.0f, juce::Decibels::gainToDecibels (peaks[c], -60.0f));
                auto& l = levels[(size_t) c];
                l = db > l ? db : juce::jmax (db, l - 1.6f);   // fast up, ~48 dB/s down at 30 Hz
                auto& h = holds[(size_t) c];
                if (db >= h) { h = db; holdAge[(size_t) c] = 0; }
                else if (++holdAge[(size_t) c] > 45) h = juce::jmax (l, h - 1.0f);
            }
            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            if (title.isNotEmpty())
            {
                g.setColour (style.title);
                g.setFont (style.titleFont);
                g.drawText (title, r.removeFromTop (16.0f), juce::Justification::centred, false);
                r.removeFromTop (3.0f);
            }
            const int n = juce::jmax (1, layout.numChannels);
            // Bars grouped by zone (Front L C R, LFE, Surround, Top), a gap between groups.
            int groups = 0, lastZone = -1;
            for (int k = 0; k < n; ++k)
            {
                const int z = layout.zone[(size_t) order[(size_t) k]];
                if (z != lastZone) { ++groups; lastZone = z; }
            }
            const float gap = groups > 1 ? 5.0f : 0.0f;
            // A lone LFE bar gets a wider slot, so its label fits beside the groups.
            float units = 0.0f;
            for (int k = 0; k < n; ++k)
                units += layout.zone[(size_t) order[(size_t) k]] == immersive::lfe ? 2.2f : 1.0f;
            const bool perChannelLabels = (r.getWidth() - gap * (float) (groups - 1)) / units >= 15.0f;
            auto labels = r.removeFromBottom (perChannelLabels ? 13.0f : 11.0f);
            const float unit = (r.getWidth() - gap * (float) (groups - 1)) / units;
            const float barW = juce::jlimit (2.5f, 12.0f, unit * 0.62f);
            const auto frac = [] (float db) { return juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f); };

            float x = r.getX();
            lastZone = -1;
            float groupStart = x;
            auto drawGroupLabel = [&] (int zone, float from, float to)
            {
                if (perChannelLabels || zone < 0) return;
                static const char* names[] = { "FRONT", "SURR", "TOP", "LFE" };
                const bool dim = zone == immersive::lfe && lfeDimmed();
                g.setColour (dim ? style.dimLabel : style.label);
                g.drawFittedText (names[zone], juce::Rectangle<float> (from - 1.0f, labels.getY(), to - from + 2.0f, labels.getHeight()).toNearestInt(),
                                  juce::Justification::centred, 1, 0.55f);
            };
            g.setFont (style.labelFont);
            for (int k = 0; k < n; ++k)
            {
                const int c = order[(size_t) k];
                const int z = layout.zone[(size_t) c];
                if (z != lastZone)
                {
                    if (lastZone >= 0) { drawGroupLabel (lastZone, groupStart, x); x += gap; }
                    groupStart = x;
                    lastZone = z;
                }
                const float slot = z == immersive::lfe ? 2.2f * unit : unit;
                const float cx = x + slot * 0.5f;
                const auto bar = juce::Rectangle<float> (cx - barW * 0.5f, r.getY(), barW, r.getHeight());
                g.setColour (style.recess);
                g.fillRoundedRectangle (bar.expanded (1.0f), 1.5f);
                const bool dim = dimmed[(size_t) c];
                const float f = frac (levels[(size_t) c]);
                if (f > 0.0f)
                {
                    juce::ColourGradient grad (style.high, bar.getX(), bar.getY(), style.low, bar.getX(), bar.getBottom(), false);
                    grad.addColour (0.25, style.mid);
                    g.setGradientFill (grad);
                    g.setOpacity (dim ? 0.35f : 1.0f);
                    g.fillRect (bar.withTop (bar.getBottom() - bar.getHeight() * f));
                    g.setOpacity (1.0f);
                }
                const float hf = frac (holds[(size_t) c]);
                if (hf > 0.0f)
                {
                    g.setColour ((holds[(size_t) c] > -0.1f ? style.high : style.label).withAlpha (dim ? 0.35f : 0.9f));
                    g.fillRect (bar.getX(), bar.getBottom() - bar.getHeight() * hf - 1.0f, bar.getWidth(), 1.5f);
                }
                if (perChannelLabels)
                {
                    g.setColour (dim ? style.dimLabel : style.label);
                    g.drawText (layout.names[(size_t) c], juce::Rectangle<float> (cx - slot * 0.5f - 4.0f, labels.getY(), slot + 8.0f, labels.getHeight()),
                                juce::Justification::centred, false);
                }
                x += slot;
            }
            drawGroupLabel (lastZone, groupStart, x);
        }

    private:
        Style style;
        immersive::Layout layout;
        juce::String title;
        std::array<float, immersive::maxChannels> levels {}, holds {};
        std::array<int, immersive::maxChannels> holdAge {};
        std::array<bool, immersive::maxChannels> dimmed {};
        std::array<int, immersive::maxChannels> order {};

        bool lfeDimmed() const
        {
            for (int c = 0; c < layout.numChannels; ++c)
                if (layout.zone[(size_t) c] == immersive::lfe) return dimmed[(size_t) c];
            return false;
        }
    };
}
