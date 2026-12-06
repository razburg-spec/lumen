#pragma once
#include "Widgets.h"
#include "../dsp/LevelScope.h"
#include <juce_dsp/juce_dsp.h>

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

    // What the live layer shows: a soft spectrum of the source and the wet signal (default),
    // or their levels scrolling on the time axis.
    enum class LiveStyle { spectrum, levels };
    void setLiveStyle (LiveStyle s) { liveStyle = s; repaint(); }

private:
    float get (const char* id) const { return state.getRawParameterValue (id)->load(); }
    float delaySeconds() const;
    juce::String delayReadout() const;
    float reverbLevelAt (float t) const;   // dB, without the level offset
    float windowSeconds() const;            // the time span shown, from the engine settings
    void paintLiveLevels (juce::Graphics&, juce::Rectangle<float> plot, float window) const;
    void paintLiveSpectrum (juce::Graphics&, juce::Rectangle<float> plot) const;
    bool updateSpectrum (double seconds);   // true while anything is visible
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
    LiveStyle liveStyle = LiveStyle::spectrum;

    // Live spectrum: the last fftSize samples of each signal, and a smoothed dB value per
    // display point (log-spaced 20 Hz - 20 kHz).
    static constexpr int fftOrder = 12, fftSize = 1 << fftOrder, numSpecPoints = 240;
    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> hann { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann, false };
    std::vector<float> dryRing, wetRing, fftData, scratch;
    int ringPos = 0;
    std::array<float, numSpecPoints> drySpec {}, wetSpec {};     // drawn curves, dB
    std::array<float, numSpecPoints> dryPower {}, wetPower {};   // time-averaged power per point
    double sinceAnalysis = 0.0, lastSampleMs = 0.0, lastAudibleMs = -1.0e9;

    juce::VBlankAttachment vblank { this, [this] { onScreenRefresh(); } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Display)
};
