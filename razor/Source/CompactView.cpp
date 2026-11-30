#include "CompactView.h"

namespace
{
    constexpr int earWidth = 38;
}

RazorCompact::RazorCompact (RazorProcessor& p)
    : processor (p),
      drive     (p.apvts, ParamID::drive,     "Drive",     ChromeKnob::Size::small),
      ceiling   (p.apvts, ParamID::ceiling,   "Ceiling",   ChromeKnob::Size::small),
      shape     (p.apvts, ParamID::shape,     "Shape",     ChromeKnob::Size::small),
      warmth    (p.apvts, ParamID::warmth,    "Warmth",    ChromeKnob::Size::small),
      transient (p.apvts, ParamID::transient, "Transient", ChromeKnob::Size::small),
      body      (p.apvts, ParamID::body,      "Body",      ChromeKnob::Size::small),
      mix       (p.apvts, ParamID::mix,       "Mix",       ChromeKnob::Size::small)
{
    for (auto* k : { &drive, &ceiling, &shape, &warmth, &transient, &body, &mix })
    {
        k->setCompact (true);
        addAndMakeVisible (k);
    }
    addAndMakeVisible (clipMeter);
    addAndMakeVisible (inMeter);
    addAndMakeVisible (outMeter);
    setSize (designWidth, designHeight);
}

void RazorCompact::poll()
{
    auto& m = processor.meters();
    inMeter.setLevel (m.inputPeak.exchange (0.0f));
    outMeter.setLevel (m.outputPeak.exchange (0.0f));
    clipMeter.setValue (m.clipDb.load());
    const bool tb = processor.apvts.getRawParameterValue (ParamID::split)->load() > 0.5f;
    if (tb == transient.isDimmed())   // Transient / Body off: its knobs are out of action
    {
        transient.setDimmed (! tb);
        body.setDimmed (! tb);
    }
    repaint (nameSection);
}

void RazorCompact::paint (juce::Graphics& g)
{
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.setOpacity (1.0f);
    g.drawImage (Rack::stripImage(), rack.toFloat(), juce::RectanglePlacement::stretchToFit);

    auto s = nameSection.toFloat().reduced (14.0f, 10.0f);
    g.setColour (Theme::legend);
    g.setFont (Theme::font (18.0f, true).withExtraKerningFactor (0.28f));
    g.drawText ("RAZOR", s.removeFromTop (22.0f), juce::Justification::centredLeft, false);
    g.setColour (Theme::scale);
    g.setFont (Theme::caps (8.0f, 0.2f));
    g.drawText ("OVERSAMPLED CLIPPER", s.removeFromTop (12.0f), juce::Justification::centredLeft, false);
    s.removeFromTop (8.0f);
    g.setColour (Theme::amberInk);
    g.setFont (Theme::font (13.0f, true));
    g.drawText (shapeName (processor.apvts.getRawParameterValue (ParamID::shape)->load()), s.removeFromTop (16.0f), juce::Justification::centredLeft, false);
    // Clip depth and audibility at a glance, on a small backlit window.
    auto lcd = s.removeFromTop (17.0f).withWidth (142.0f);
    g.setColour (juce::Colour (0xff07090a));
    g.fillRoundedRectangle (lcd, 2.5f);
    auto& m = processor.meters();
    const float clip = m.clipDb.load(), aud = m.audibilityDb.load();
    g.setColour (juce::Colour (0xfff3d9a6));
    g.setFont (Theme::font (10.5f, true));
    g.drawFittedText ("CLIP " + (clip < 0.05f ? juce::String ("0.0") : "-" + juce::String (clip, 1)) + "   "
                          + (clip < 0.05f ? juce::String ("clean") : aud < -40.0f ? juce::String ("clean") : aud < -26.0f ? juce::String ("colour") : juce::String ("audible")),
                      lcd.reduced (6.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
}

void RazorCompact::resized()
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
    for (auto* k : { &drive, &ceiling, &shape, &warmth, &transient, &body, &mix })
        k->setBounds (row.removeFromLeft (w).withHeight (knobSection.getHeight() + 2));

    auto mr = meterSection.reduced (8, 4);
    inMeter.setBounds (mr.removeFromLeft (40));
    outMeter.setBounds (mr.removeFromRight (40));
    clipMeter.setBounds (mr.withSizeKeepingCentre (juce::jmin (mr.getWidth(), 136), mr.getHeight()));
}

juce::String RazorCompact::layoutJson() const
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
    parts->setProperty ("clipMeter", rect (clipMeter.getBounds()));
    parts->setProperty ("inMeter", rect (inMeter.getBounds()));
    parts->setProperty ("outMeter", rect (outMeter.getBounds()));
    root->setProperty ("parts", juce::var (parts));
    root->setProperty ("buttons", juce::var (new juce::DynamicObject()));
    return juce::JSON::toString (juce::var (root));
}
