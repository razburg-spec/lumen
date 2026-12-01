#pragma once
#include "Widgets.h"
#include "../dsp/LevelScope.h"

// The large display: one time axis showing the dry hit, the delay taps, the shimmer
// shimmer climb and the reverb envelope, each in its engine colour. Drawn from the current
// parameter values, so it answers every knob move immediately.
// Behind it runs a live graph while audio plays: the source level (white) against the wet
// level (cyan), scrolling on the same time and dB axes, so a hit and the tail it leaves can
// be compared with the drawn envelope.
class Display : public juce::Component
{
public:
    Display (APVTS&, LevelScope&);
    ~Display() override;

    void paint (juce::Graphics&) override;

    // Called from the editor's timer; repaints only when a parameter changed.
    void poll();

    // Takes the newest live levels and moves the live graph on by `seconds` (called every
    // screen refresh; public so the screenshot tool can drive it without a display).
    void advanceLive (double seconds);

private:
    float get (const char* id) const { return state.getRawParameterValue (id)->load(); }
    float delaySeconds() const;
    juce::String delayReadout() const;
    float reverbLevelAt (float t) const;   // dB, without the level offset
    float windowSeconds() const;            // the time span shown, from the engine settings
    void paintLive (juce::Graphics&, juce::Rectangle<float> plot, float window) const;
    void onScreenRefresh();

    APVTS& state;
    std::vector<std::atomic<float>*> watched;
    std::vector<float> lastValues;

    // Live graph: a ring of the last ~25 s of level frames, and the display clock (in frames)
    // that glides with the screen refresh rather than jumping with each audio block.
    LevelScope& levels;
    std::vector<LevelScope::Frame> history;
    juce::int64 received = 0, lastLoud = -1000000;
    double clock = -1.0, burst = 4.0, lastTickMs = 0.0, lastArrivalMs = 0.0;
    bool liveShown = false;
    juce::Rectangle<int> plotArea;
    juce::VBlankAttachment vblank { this, [this] { onScreenRefresh(); } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Display)
};
