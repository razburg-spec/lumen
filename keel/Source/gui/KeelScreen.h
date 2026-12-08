#pragma once
#include "Theme.h"
#include "Widgets.h"
#include "../PluginProcessor.h"
#include <obsidian/Analyzer.h>

// The relationship screen, 20 - 400 Hz: the kick's spectrum rises from the centre line (amber), the
// bass's hangs below it (blue), and where the two overlap the screen glows. The crossover line shows
// who owns the sub; Carve shows as bars eating into the bass at each band. Under it, a strip with
// the last three seconds of how much room the bass made under each kick.
class KeelScreen : public juce::Component,
                   public juce::SettableTooltipClient
{
public:
    explicit KeelScreen (KeelProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void poll();   // ~60 Hz from the editor

    const KeelProcessor::SumReadout& sum() const { return lastSum; }

private:
    float xForHz (float hz) const;
    float heightForDb (float db, float half) const;
    juce::Path halfPath (const std::vector<float>& db, bool up) const;

    KeelProcessor& processor;
    Obsidian::Analyzer kickAnalyzer { 13 }, bassAnalyzer { 13 };
    std::vector<float> kickSamples, bassSamples;
    std::vector<float> kickDb, bassDb;
    std::array<float, KeelLink::numBands> bandCut {};
    std::vector<float> history;          // carve depth, newest last
    int historyPos = 0;
    KeelProcessor::SumReadout lastSum;
    bool haveSpectrum = false;
    int frame = 0;

    juce::Rectangle<float> plot, strip;
};
