#include "CompactView.h"

namespace
{
    constexpr int earWidth = 38;
}

VertexCompact::VertexCompact (VertexProcessor& p)
    : processor (p),
      mode        (p.apvts, ParamID::mode,        "Mode",      ChromeKnob::Size::small),
      input       (p.apvts, ParamID::input,       "Input",     ChromeKnob::Size::small),
      ceiling     (p.apvts, ParamID::ceiling,     "Ceiling",   ChromeKnob::Size::small),
      release     (p.apvts, ParamID::release,     "Release",   ChromeKnob::Size::small),
      lookahead   (p.apvts, ParamID::lookahead,   "Lookahead", ChromeKnob::Size::small),
      bassProtect (p.apvts, ParamID::bassProtect, "Bass Prot.", ChromeKnob::Size::small),
      width       (p.apvts, ParamID::width,       "Width",     ChromeKnob::Size::small),
      zoneLink    (p.apvts, ParamID::zoneLink,    "Zone Link", ChromeKnob::Size::small)
{
    for (auto* k : { &mode, &input, &ceiling, &release, &lookahead, &bassProtect, &width })
    {
        k->setCompact (true);
        addAndMakeVisible (k);
    }
    zoneLink.setCompact (true);
    addChildComponent (zoneLink);
    const bool imm = p.busLayout().isImmersive();
    width.setVisible (! imm);
    zoneLink.setVisible (imm);
    addAndMakeVisible (grMeter);
    addAndMakeVisible (inMeter);
    addAndMakeVisible (outMeter);
    setSize (designWidth, designHeight);
}

void VertexCompact::poll()
{
    auto& m = processor.meters();
    inMeter.setLevel (m.inputPeak.exchange (0.0f));
    outMeter.setLevel (m.outputPeak.exchange (0.0f));
    grMeter.setValue (m.gainReductionDb.load());
    repaint (nameSection);
}

void VertexCompact::paint (juce::Graphics& g)
{
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.setOpacity (1.0f);
    g.drawImage (Rack::stripImage(), rack.toFloat(), juce::RectanglePlacement::stretchToFit);

    auto s = nameSection.toFloat().reduced (14.0f, 10.0f);
    g.setColour (Theme::legend);
    g.setFont (Theme::font (18.0f, true).withExtraKerningFactor (0.28f));
    g.drawText ("VERTEX", s.removeFromTop (22.0f), juce::Justification::centredLeft, false);
    g.setColour (Theme::scale);
    g.setFont (Theme::caps (8.0f, 0.2f));
    g.drawText ("TRUE PEAK LIMITER", s.removeFromTop (12.0f), juce::Justification::centredLeft, false);
    s.removeFromTop (8.0f);
    const int m = juce::roundToInt (processor.apvts.getRawParameterValue (ParamID::mode)->load());
    g.setColour (Theme::amberInk);
    g.setFont (Theme::font (13.0f, true));
    g.drawText (Choices::modes()[m], s.removeFromTop (16.0f), juce::Justification::centredLeft, false);
    // Loudness at a glance, on a small backlit window.
    auto lcd = s.removeFromTop (17.0f).withWidth (142.0f);
    g.setColour (juce::Colour (0xff07090a));
    g.fillRoundedRectangle (lcd, 2.5f);
    const float st = processor.getEngine().loudness.shortTerm(), integ = processor.getEngine().loudness.integrated();
    auto txt = [] (float v) { return v <= -99.0f ? juce::String ("--") : juce::String (v, 1); };
    g.setColour (juce::Colour (0xfff3d9a6));
    g.setFont (Theme::font (10.5f, true));
    g.drawFittedText ("S " + txt (st) + "   I " + txt (integ) + " LUFS", lcd.reduced (6.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
}

void VertexCompact::resized()
{
    rack = getLocalBounds().reduced (10, 5);
    auto plate = rack.reduced (earWidth + 12, 9);
    nameSection = plate.removeFromLeft (170);
    plate.removeFromLeft (12);
    knobSection = plate.removeFromLeft (7 * 78 + 16);
    plate.removeFromLeft (12);
    meterSection = plate.removeFromLeft (232);
    plate.removeFromLeft (12);
    controls = plate;

    auto row = knobSection.reduced (8, 0).withTrimmedTop (-2);
    const int w = row.getWidth() / 7;
    for (auto* k : { &mode, &input, &ceiling, &release, &lookahead, &bassProtect, &width })
        k->setBounds (row.removeFromLeft (w).withHeight (knobSection.getHeight() + 2));
    zoneLink.setBounds (width.getBounds());

    auto mr = meterSection.reduced (8, 4);
    inMeter.setBounds (mr.removeFromLeft (40));
    outMeter.setBounds (mr.removeFromRight (40));
    grMeter.setBounds (mr.withSizeKeepingCentre (juce::jmin (mr.getWidth(), 136), mr.getHeight()));
}

juce::String VertexCompact::layoutJson() const
{
    auto* root = new juce::DynamicObject();
    auto rect = [] (juce::Rectangle<int> r) { return juce::var (juce::Array<juce::var> { r.getX(), r.getY(), r.getWidth(), r.getHeight() }); };
    root->setProperty ("rack", rect (rack));
    root->setProperty ("earWidth", earWidth);
    auto* sections = new juce::DynamicObject();
    sections->setProperty ("name", rect (nameSection));
    sections->setProperty ("knobs", rect (knobSection));
    sections->setProperty ("meter", rect (meterSection));
    sections->setProperty ("controls", rect (controls));
    root->setProperty ("sections", juce::var (sections));
    auto* parts = new juce::DynamicObject();
    parts->setProperty ("grMeter", rect (grMeter.getBounds()));
    parts->setProperty ("inMeter", rect (inMeter.getBounds()));
    parts->setProperty ("outMeter", rect (outMeter.getBounds()));
    root->setProperty ("parts", juce::var (parts));
    root->setProperty ("buttons", juce::var (new juce::DynamicObject()));
    return juce::JSON::toString (juce::var (root));
}
