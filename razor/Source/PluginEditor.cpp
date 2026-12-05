#include <rba/ParamValue.h>
#include "PluginEditor.h"
#include <rba/EditorSize.h>

namespace
{
    constexpr int toolbarHeight = 50;
    constexpr int footerHeight = 32;
    constexpr int earWidth = 38;
    constexpr int knobSlot = 90;

    rba::ActivationStyle activationStyle()
    {
        rba::ActivationStyle s { Theme::bg, Theme::surface, Theme::raised, Theme::line, Theme::text, Theme::muted, Theme::faint,
                                 Theme::amber, Theme::brandTop, Theme::brandBottom, Theme::brandCyan, Theme::ledRed, {} };
        s.drawLogo = [] (juce::Graphics& g, juce::Rectangle<float> area) { drawBrandMark (g, area); };
        return s;
    }

    const char* shapeBlurb (float pct)
    {
        if (pct < 4.0f)  return "Hard: a straight cut at the ceiling. The most level, the most edge.";
        if (pct < 30.0f) return "Crisp: a short knee just under the ceiling. Clean, loud, still sharp.";
        if (pct < 55.0f) return "Smooth: a wider knee. Peaks fold over gently, less bite.";
        if (pct < 80.0f) return "Round: starts bending early. Thicker, softer, tape-like.";
        return "Saturate: bends from far below the ceiling. Warm drive more than a clip.";
    }

    rba::ChannelMeterStrip::Style rackMeterStyle()
    {
        rba::ChannelMeterStrip::Style s;
        s.recess = juce::Colour (0xff09090a);
        s.label = Theme::scale;
        s.dimLabel = Theme::scale.withAlpha (0.45f);
        s.title = Theme::legend;
        s.low = Theme::ledGreen; s.mid = Theme::ledYellow; s.high = Theme::ledRed;
        s.labelFont = Theme::caps (8.0f, 0.06f);
        s.titleFont = Theme::font (10.5f);
        return s;
    }
}

//==============================================================================
RazorView::RazorView (RazorProcessor& p)
    : processor (p),
      shape      (p.apvts, ParamID::shape,      "Shape"),
      warmth     (p.apvts, ParamID::warmth,     "Warmth"),
      screen     (p.getEngine(), p.apvts),
      drive      (p.apvts, ParamID::drive,      "Drive"),
      ceiling    (p.apvts, ParamID::ceiling,    "Ceiling"),
      mix        (p.apvts, ParamID::mix,        "Mix"),
      transient  (p.apvts, ParamID::transient,  "Transient"),
      body       (p.apvts, ParamID::body,       "Body"),
      speed      (p.apvts, ParamID::speed,      "Speed"),
      crossover  (p.apvts, ParamID::crossover,  "Crossover"),
      lowBand    (p.apvts, ParamID::lowBand,    "Low"),
      highBand   (p.apvts, ParamID::highBand,   "High"),
      oversample (p.apvts, ParamID::oversample, "Oversample", ChromeKnob::Size::small),
      renderOs   (p.apvts, ParamID::renderOs,   "Offline",    ChromeKnob::Size::small),
      stereo     (p.apvts, ParamID::stereo,     "Stereo",     ChromeKnob::Size::small),
      levelMatchAttachment (p.apvts, ParamID::levelMatch, levelMatch),
      lockAttachment       (p.apvts, ParamID::lock, lock),
      deltaAttachment      (p.apvts, ParamID::delta, delta),
      splitAttachment      (p.apvts, ParamID::split, split),
      bandsAttachment      (p.apvts, ParamID::bands, bands),
      splitWatch (*p.apvts.getParameter (ParamID::split), [this] (float) { updateSections(); }),
      bandsWatch (*p.apvts.getParameter (ParamID::bands), [this] (float) { updateSections(); }),
      shapeWatch (*p.apvts.getParameter (ParamID::shape), [this] (float) { repaint (modeSection); }),
      zoneLink   (p.apvts, ParamID::zoneLink,   "Zone Link",  ChromeKnob::Size::small),
      processLfeAttachment (p.apvts, ParamID::processLfe, processLfe),
      lfeWatch   (*p.apvts.getParameter (ParamID::processLfe), [this] (float) { updateImmersive(); }),
      channelMeters (rackMeterStyle()),
      presets (p.apvts, p.history),
      licence (*p.licence),
      licenceBadge (*p.licence, activationStyle())
{
    shape.setScaleLabels ({ "HARD", "50", "SAT" });
    warmth.setScaleLabels ({ "0", "50", "100" });
    drive.setScaleLabels ({ "-12", "+6", "+24" });
    ceiling.setScaleLabels ({ "-12", "-6", "0" });
    mix.setScaleLabels ({ "0", "50", "100" });
    transient.setScaleLabels ({ "0", "-6", "-12" });
    body.setScaleLabels ({ "0", "-6", "-12" });
    speed.setScaleLabels ({ "3", "15", "80" });
    crossover.setScaleLabels ({ "40", "140", "500" });
    lowBand.setScaleLabels ({ "-12", "0", "+12" });
    highBand.setScaleLabels ({ "-12", "0", "+12" });
    oversample.setScaleLabels ({ "1x", "2x", "4x", "8x", "16x" });
    renderOs.setScaleLabels ({ "=", "8x", "16x", "32x" });
    stereo.setScaleLabels ({ "L/R", "M/S" });
    zoneLink.setScaleLabels ({ "0", "50", "100" });

    for (auto* c : std::initializer_list<juce::Component*> { &shape, &warmth, &clipMeter, &inMeter, &outMeter, &screen,
                                                             &drive, &ceiling, &mix, &transient, &body, &speed, &crossover, &lowBand, &highBand,
                                                             &oversample, &renderOs, &stereo, &levelMatch, &lock, &delta, &split, &bands })
        addAndMakeVisible (c);

    shape.slider.setTooltip ("Shape: one continuous curve from a hard clip (left) through ever softer knees to a rounded saturation (right)");
    warmth.slider.setTooltip ("Warmth: makes the curve asymmetric (the negative side bends earlier and lower) for even harmonics, like a valve");
    drive.slider.setTooltip ("Drive into the clipper: how hard the peaks are pushed into the ceiling");
    ceiling.slider.setTooltip ("Highest level the output may reach");
    mix.slider.setTooltip ("Blend of the clipped and the unclipped signal (parallel clipping)");
    transient.slider.setTooltip ("How far below the ceiling the attacks are clipped (snare and kick hits)");
    body.slider.setTooltip ("How far below the ceiling everything between the attacks is clipped (bass, sustain)");
    speed.slider.setTooltip ("How long an attack lasts for the detector: short catches only the first click, long the whole hit");
    split.setTooltip ("Transient / Body: clip the attacks and the body at their own depths");
    crossover.slider.setTooltip ("Where the low band ends and the high band begins");
    lowBand.slider.setTooltip ("Low band's own ceiling, relative to Ceiling. Lower: the low end is clipped first. Higher: it is left to the final stage");
    highBand.slider.setTooltip ("High band's own ceiling, relative to Ceiling. Lower both bands to stop the bass from distorting the top");
    bands.setTooltip ("Split Bands: clip the lows and the highs separately before the final clipper (less intermodulation)");
    oversample.slider.setTooltip ("Oversampling while you play. Above 1x Shear also uses anti-derivative anti-aliasing");
    renderOs.slider.setTooltip ("Oversampling when the host renders offline (bounce / export). = uses the real-time setting");
    stereo.slider.setTooltip ("L/R: each channel clipped on its own. M/S: only the centre is clipped, the sides stay clean");
    levelMatch.setTooltip ("Level Match: takes the Drive back out, so you judge the clipping and not just louder");
    lock.setTooltip ("Lock: holds the ceiling exactly after the oversampling filters, with a 0.5 ms look-ahead (no extra clipping)");
    delta.setTooltip ("Delta: listen only to what the clipper takes away");

    for (auto* c : std::initializer_list<juce::Component*> { &zoneLink, &processLfe, &channelMeters })
        addChildComponent (c);
    zoneLink.slider.setTooltip ("Zone Link: how tightly the speaker zones (front, surrounds, tops) clip together.\n"
                                "100%: one detector and one Lock for all channels, so the image never shifts. "
                                "0%: each zone clips on its own");
    processLfe.setTooltip ("Process LFE: clip the LFE channel too (as its own zone). Off: the LFE passes untouched");
    updateImmersive();

    splitWatch.sendInitialUpdate();
    bandsWatch.sendInitialUpdate();

    // Toolbar
    for (auto* c : std::initializer_list<juce::Component*> { &presets, &undoButton, &redoButton, &resetButton, &helpButton })
        addAndMakeVisible (c);
    undoButton.setTooltip ("Undo (up to 100 steps)");
    redoButton.setTooltip ("Redo");
    resetButton.setTooltip ("Reset everything to the initial state");
    helpButton.setTooltip ("User guide");
    undoButton.onClick = [this] { processor.history.undo(); };
    redoButton.onClick = [this] { processor.history.redo(); };
    resetButton.onClick = [this] { presets.resetAll(); };
    helpButton.onClick = [this] { showManual (manual == nullptr); };
    processor.history.addChangeListener (this);
    updateHistoryButtons();

#if ! RBA_IN_RACK   // inside the Pro Partner Rack, the rack shows the update notice and activation
    addChildComponent (update);
    update.onVisibilityChanged = [this] { resized(); repaint(); };
    addAndMakeVisible (licenceBadge);
    licenceBadge.onClick = [this] { showActivation (true); };
    if (! licence.isActivated())
        showActivation (true);
#endif
}

RazorView::~RazorView()
{
    processor.history.removeChangeListener (this);
}

void RazorView::updateSections()
{
    const bool tb = rba::currentValue (processor.apvts, ParamID::split) > 0.5f;
    const bool bd = rba::currentValue (processor.apvts, ParamID::bands) > 0.5f;
    for (auto* k : { &transient, &body, &speed })
        k->setDimmed (! tb, "(Off)");
    for (auto* k : { &crossover, &lowBand, &highBand })
        k->setDimmed (! bd, "(Off)");
    repaint();
}

void RazorView::updateImmersive()
{
    const auto l = processor.busLayout();
    const bool imm = l.isImmersive();
    const bool lfeProcessed = rba::currentValue (processor.apvts, ParamID::processLfe) > 0.5f;
    if (imm != immersive || l.numChannels != shownLayout.numChannels || l.description != shownLayout.description)
    {
        immersive = imm;
        shownLayout = l;
        channelMeters.setLayout (l);
        stereo.setVisible (! imm);
        zoneLink.setVisible (imm);
        processLfe.setVisible (imm && l.hasLfe());
        channelMeters.setVisible (imm);
        resized();
    }
    for (int c = 0; c < l.numChannels; ++c)
        channelMeters.setDimmed (c, l.zone[(size_t) c] == rba::immersive::lfe && ! lfeProcessed);
    channelMeters.setTitle (l.description);
    repaint();
}

void RazorView::changeListenerCallback (juce::ChangeBroadcaster*)
{
    updateHistoryButtons();
}

void RazorView::updateHistoryButtons()
{
    undoButton.setEnabled (processor.history.canUndo());
    redoButton.setEnabled (processor.history.canRedo());
}

void RazorView::showManual (bool show)
{
    if (! show)
    {
        manual.reset();
        return;
    }
    manual = std::make_unique<ManualPanel>();
    manual->onClose = [this] { juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<RazorView> (this)]
                                                                 { if (safe != nullptr) safe->showManual (false); }); };
    addAndMakeVisible (*manual);
    manual->setBounds (getLocalBounds());
    manual->grabKeyboardFocus();
    if (activation != nullptr)
        activation->toFront (false);
}

void RazorView::showActivation (bool show)
{
    if (! show)
    {
        activation.reset();
        return;
    }
    activation = std::make_unique<rba::ActivationPanel> (licence, activationStyle());
    activation->onClose = [this] { juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<RazorView> (this)]
                                                                     { if (safe != nullptr) safe->showActivation (false); }); };
    addAndMakeVisible (*activation);
    activation->setBounds (getLocalBounds());
}

void RazorView::poll()
{
    auto& m = processor.meters();
    inMeter.setLevel (m.inputPeak.exchange (0.0f));
    outMeter.setLevel (m.outputPeak.exchange (0.0f));
    clipMeter.setValue (m.clipDb.load());
    const float aud = m.audibilityDb.load();
    const juce::String character = m.clipDb.load() > 0.05f ? (aud < -40.0f ? "clean" : aud < -26.0f ? "colour" : "audible") : juce::String();
    if (immersive)
    {
        // Clip depth per zone under the needle (front, surrounds, tops, LFE when clipped).
        juce::StringArray parts;
        const char* names[] = { "F", "S", "T", "LFE" };
        const bool lfeOn = rba::currentValue (processor.apvts, ParamID::processLfe) > 0.5f;
        for (int z = 0; z < rba::immersive::numZones; ++z)
            if (shownLayout.hasZone (z) && (z != rba::immersive::lfe || lfeOn))
            {
                auto& shown = zoneShown[(size_t) z];
                shown = juce::jmax (m.zoneClipDb[(size_t) z].exchange (0.0f), shown - 0.25f);   // ~7.5 dB/s fall at 30 Hz
                parts.add (juce::String (names[z]) + " " + juce::String (shown, 1));
            }
        clipMeter.setReadout (parts.joinIntoString ("  "));
        float peaks[rba::immersive::maxChannels];
        for (int c = 0; c < shownLayout.numChannels; ++c)
            peaks[c] = m.channelPeak[(size_t) c].exchange (0.0f);
        channelMeters.setLevels (peaks, shownLayout.numChannels);
    }
    else
        clipMeter.setReadout (character);
    if (processor.getTotalNumOutputChannels() != shownLayout.numChannels)
        updateImmersive();   // the host changed the track's format
    screen.refresh();
}

void RazorView::paint (juce::Graphics& g)
{
    g.fillAll (Theme::bg);

    // Toolbar strip.
    auto bar = getLocalBounds().removeFromTop (toolbarHeight).toFloat();
    g.setGradientFill (juce::ColourGradient (Theme::surface, 0.0f, 0.0f, Theme::bg, 0.0f, bar.getBottom(), false));
    g.fillRect (bar);
    drawBrandMark (g, juce::Rectangle<float> (16.0f, 11.0f, 28.0f, 28.0f));
    g.setColour (Theme::text);
    g.setFont (Theme::font (17.0f, true).withExtraKerningFactor (0.28f));
    g.drawText ("SHEAR", juce::Rectangle<float> (54.0f, 8.0f, 160.0f, 20.0f), juce::Justification::centredLeft, false);
    g.setColour (Theme::brandCyan.withAlpha (0.85f));
    g.setFont (Theme::caps (8.5f, 0.22f));
    g.drawText ("RAZ BURG AUDIOCRAFTS", juce::Rectangle<float> (55.0f, 28.0f, 200.0f, 12.0f), juce::Justification::centredLeft, false);
    g.setColour (Theme::faint);
    g.setFont (Theme::caps (9.5f));
    g.drawText ("PRESET", juce::Rectangle<int> (presets.getX() - 64, presets.getY(), 60, presets.getHeight()).toFloat(), juce::Justification::centredRight, false);

    // The rack unit is a 3D render (ears, faceplate, recessed sections, bezels); labels go on top.
    const auto rack = rackArea.toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillRoundedRectangle (rack.translated (0.0f, 4.0f).expanded (2.0f), 6.0f);
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.setOpacity (1.0f);
    g.drawImage (Rack::panelImage(), rack, juce::RectanglePlacement::stretchToFit);
    const auto plate = rack.reduced ((float) earWidth, 0.0f);

    {
        const auto badge = juce::Rectangle<float> (360.0f, 20.0f).withCentre ({ plate.getCentreX(), plate.getY() + 15.0f });
        g.setColour (juce::Colour (0xff1b1c1e));
        g.setFont (Rack::seriesFont (12.0f).withExtraKerningFactor (0.18f));
        g.drawText ("PRO PARTNER PACK", badge, juce::Justification::centred, false);
    }

    Rack::paintSectionTitle (g, screenSection.toFloat(), "Clip Map");
    Rack::paintSectionTitle (g, clipSection.toFloat(), "Clipper");
    Rack::paintSectionTitle (g, tbSection.toFloat(), "Transient / Body");
    Rack::paintSectionTitle (g, bandSection.toFloat(), "Bands");
    Rack::paintSectionTitle (g, outSection.toFloat(), "Quality");

    // Model name, screen-printed on the left like a unit's front panel.
    {
        auto s = modeSection.toFloat().reduced (16.0f, 12.0f);
        g.setColour (Theme::legend);
        g.setFont (Theme::font (24.0f, true).withExtraKerningFactor (0.30f));
        g.drawText ("SHEAR", s.removeFromTop (28.0f), juce::Justification::centredLeft, false);
        g.setColour (Theme::scale);
        g.setFont (Theme::caps (9.0f, 0.22f));
        g.drawText ("OVERSAMPLED CLIPPER", s.removeFromTop (14.0f), juce::Justification::centredLeft, false);
        g.setColour (Theme::amberInk.withAlpha (0.9f));
        g.setFont (Theme::font (11.0f));
        g.drawFittedText (shapeBlurb (rba::currentValue (processor.apvts, ParamID::shape)),
                          modeSection.reduced (14, 10).removeFromBottom (30), juce::Justification::centred, 2);
    }

    {
        g.setColour (Theme::scale.withAlpha (0.8f));
        g.setFont (Theme::font (10.0f));
        const double ms = 1000.0 * processor.getLatencySamples() / juce::jmax (1.0, processor.getSampleRate());
        g.drawText (juce::String (processor.meters().oversamplingInUse.load()) + "x in use  " + juce::String::fromUTF8 ("\xc2\xb7") + "  latency "
                        + juce::String (ms, 1) + " ms",
                    outSection.toFloat().removeFromBottom (18.0f).translated (0.0f, -2.0f), juce::Justification::centred, false);
    }

    // Footer: version bottom-left, update notice bottom-right.
    auto footer = getLocalBounds().removeFromBottom (footerHeight).reduced (18, 0).toFloat();
    g.setFont (Theme::caps (9.5f, 0.14f));
    g.setColour (Theme::faint);
    g.drawText (juce::String::fromUTF8 ("RAZ BURG AUDIOCRAFTS  \xc2\xb7  SHEAR ") + JucePlugin_VersionString, footer, juce::Justification::centredLeft, false);
    if (! update.isVisible())
    {
        g.setFont (Theme::font (11.0f));
        g.drawText (juce::String::fromUTF8 ("Double-click a knob: reset  \xc2\xb7  Shift-drag: fine  \xc2\xb7  Red: clipped attacks, blue: clipped body"), footer, juce::Justification::centredRight, false);
    }
}

void RazorView::resized()
{
    auto r = getLocalBounds();
    auto bar = r.removeFromTop (toolbarHeight).reduced (16, 0).withSizeKeepingCentre (getWidth() - 32, 30);
    {
        const auto footer = r.removeFromBottom (footerHeight).reduced (18, 0);
        update.setBounds (footer.withLeft (footer.getRight() - update.getIdealWidth()).withSizeKeepingCentre (update.getIdealWidth(), 24));
    }

    bar.removeFromLeft (240);
    presets.setBounds (bar.removeFromLeft (360));
    licenceBadge.setBounds (bar.removeFromRight (124));
    bar.removeFromRight (18);
    helpButton.setBounds (bar.removeFromRight (34));
    bar.removeFromRight (16);
    resetButton.setBounds (bar.removeFromRight (70));
    bar.removeFromRight (8);
    redoButton.setBounds (bar.removeFromRight (34));
    bar.removeFromRight (6);
    undoButton.setBounds (bar.removeFromRight (34));
    if (activation != nullptr) activation->setBounds (getLocalBounds());
    if (manual != nullptr)     manual->setBounds (getLocalBounds());

    rackArea = r.reduced (10, 6);
    auto plate = rackArea.reduced (earWidth + 12, 0).withTrimmedTop (32).withTrimmedBottom (12);

    // Top row: name and curve knobs | clip-depth meter between the level ladders | Clip Map screen.
    auto top = plate.removeFromTop (252);
    plate.removeFromTop (12);
    modeSection = top.removeFromLeft (250);
    top.removeFromLeft (12);
    screenSection = top.removeFromRight (446);
    top.removeFromRight (12);
    meterSection = top;

    {
        auto row = modeSection.withTrimmedTop (60).withTrimmedBottom (38).reduced (6, 0);
        const int w = row.getWidth() / 2;
        shape.setBounds (row.removeFromLeft (w).withSizeKeepingCentre (w + 6, 128).translated (0, 4));
        warmth.setBounds (row.withSizeKeepingCentre (w + 6, 128).translated (0, 4));
    }
    {
        auto m = meterSection.reduced (14, 14);
        inMeter.setBounds (m.removeFromLeft (56));
        outMeter.setBounds (m.removeFromRight (56));
        clipMeter.setBounds (m.reduced (12, 0).withSizeKeepingCentre (juce::jmin (m.getWidth() - 24, 320), m.getHeight()));
    }
    screen.setBounds (screenSection.reduced (14, 0).withTrimmedTop (32).withTrimmedBottom (14));
    // Immersive: the per-channel bars sit in the Clip Map where the transfer curve was.
    screen.setSideWidth (immersive ? 196.0f : 0.0f);
    channelMeters.setBounds (screen.sideArea() + screen.getPosition());

    // Bottom row: clipper | transient / body | bands | quality.
    auto bottom = plate;
    clipSection = bottom.removeFromLeft (knobSlot * 3 + 24);
    bottom.removeFromLeft (12);
    tbSection = bottom.removeFromLeft (knobSlot * 3 + 24);
    bottom.removeFromLeft (12);
    bandSection = bottom.removeFromLeft (knobSlot * 3 + 24);
    bottom.removeFromLeft (12);
    outSection = bottom;

    auto place = [] (juce::Rectangle<int> area, std::initializer_list<juce::Component*> knobs)
    {
        auto row = area.reduced (12, 0).withTrimmedTop (34).withHeight (128);
        const int w = row.getWidth() / (int) knobs.size();
        for (auto* k : knobs)
            k->setBounds (row.removeFromLeft (w).expanded (14, 0));
    };
    place (clipSection, { &drive, &ceiling, &mix });
    place (tbSection, { &transient, &body, &speed });
    place (bandSection, { &crossover, &lowBand, &highBand });
    {
        auto row = outSection.reduced (6, 0).withTrimmedTop (36).withHeight (110);
        const int w = row.getWidth() / 3;
        oversample.setBounds (row.removeFromLeft (w));
        renderOs.setBounds (row.removeFromLeft (w));
        stereo.setBounds (row);
        zoneLink.setBounds (row);
    }

    const int buttonY = clipSection.getY() + 34 + 136 - 8;
    auto under = [buttonY] (juce::Component& b, const juce::Component& knob, int w = 64)
    {
        b.setBounds (knob.getBounds().getCentreX() - w / 2, buttonY, w, 54);
    };
    under (levelMatch, drive, 80);
    under (lock, ceiling);
    under (delta, mix);
    under (split, body);
    under (bands, lowBand);
    under (processLfe, zoneLink);
    repaint();
}

juce::String RazorView::layoutJson() const
{
    auto* root = new juce::DynamicObject();
    auto rect = [] (juce::Rectangle<float> r)
    {
        juce::Array<juce::var> a { r.getX(), r.getY(), r.getWidth(), r.getHeight() };
        return juce::var (a);
    };
    root->setProperty ("size", rect (getLocalBounds().toFloat()));
    root->setProperty ("rack", rect (rackArea.toFloat()));
    root->setProperty ("earWidth", earWidth);
    auto* sections = new juce::DynamicObject();
    sections->setProperty ("mode", rect (modeSection.toFloat()));
    sections->setProperty ("meter", rect (meterSection.toFloat()));
    sections->setProperty ("screen", rect (screenSection.toFloat()));
    sections->setProperty ("clip", rect (clipSection.toFloat()));
    sections->setProperty ("tb", rect (tbSection.toFloat()));
    sections->setProperty ("bands", rect (bandSection.toFloat()));
    sections->setProperty ("out", rect (outSection.toFloat()));
    root->setProperty ("sections", juce::var (sections));
    auto* knobs = new juce::DynamicObject();
    for (auto [name, k] : std::initializer_list<std::pair<const char*, const ChromeKnob*>> {
             { "shape", &shape }, { "warmth", &warmth }, { "drive", &drive }, { "ceiling", &ceiling }, { "mix", &mix },
             { "transient", &transient }, { "body", &body }, { "speed", &speed }, { "crossover", &crossover },
             { "lowBand", &lowBand }, { "highBand", &highBand }, { "oversample", &oversample }, { "renderOs", &renderOs }, { "stereo", &stereo } })
        knobs->setProperty (name, rect (k->getDialBounds() + k->getPosition().toFloat()));
    root->setProperty ("knobs", juce::var (knobs));
    auto* parts = new juce::DynamicObject();
    for (auto [name, c] : std::initializer_list<std::pair<const char*, const juce::Component*>> {
             { "grMeter", &clipMeter }, { "inMeter", &inMeter }, { "outMeter", &outMeter }, { "screen", &screen } })
        parts->setProperty (name, rect (c->getBounds().toFloat()));
    root->setProperty ("parts", juce::var (parts));
    auto* buttons = new juce::DynamicObject();
    for (auto [name, c] : std::initializer_list<std::pair<const char*, const juce::Component*>> {
             { "levelMatch", &levelMatch }, { "lock", &lock }, { "delta", &delta }, { "split", &split }, { "bands", &bands } })
        buttons->setProperty (name, rect (c->getBounds().toFloat()));
    root->setProperty ("buttons", juce::var (buttons));
    return juce::JSON::toString (juce::var (root));
}

//==============================================================================
RazorEditor::RazorEditor (RazorProcessor& p)
    : AudioProcessorEditor (p), view (p)
{
    view.setLookAndFeel (&lookAndFeel);
    view.setBounds (0, 0, RazorView::designWidth, RazorView::designHeight);
    addAndMakeVisible (view);

    constexpr double aspect = (double) RazorView::designWidth / (double) RazorView::designHeight;
    setResizable (true, true);
    setResizeLimits (RazorView::designWidth * 6 / 10, RazorView::designHeight * 6 / 10,
                     RazorView::designWidth * 3, RazorView::designHeight * 3);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio (aspect);
    // Opens large (or at the size the user last chose), so knobs and text are easy to read.
    openScale = rba::EditorSize::initialScale ("Razor", RazorView::designWidth, RazorView::designHeight, 0.6f, 3.0f, p.wrapperType);
    rba::EditorSize::OnScreenCheck::attach (*this, "Razor");
    setSize (juce::roundToInt (RazorView::designWidth * openScale), juce::roundToInt (RazorView::designHeight * openScale));

    startTimerHz (30);
}

RazorEditor::~RazorEditor()
{
    const float s = (float) getWidth() / (float) RazorView::designWidth;
    if (std::abs (s - openScale) > 0.01f)
        rba::EditorSize::rememberScale ("Razor", s);
    view.setLookAndFeel (nullptr);
}

void RazorEditor::resized()
{
    const auto scale = (float) getWidth() / (float) RazorView::designWidth;
    view.setTransform (juce::AffineTransform::scale (scale));
    // Remember a size the user picked as soon as they pick it (some hosts keep the window alive when closed).
    if (scale > 0.0f && openScale > 0.0f && std::abs (scale - openScale) > 0.01f)
        rba::EditorSize::rememberScaleSoon ("Razor", scale);
}
