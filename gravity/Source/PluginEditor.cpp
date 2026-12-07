#include <rba/ParamValue.h>
#include "PluginEditor.h"
#include <rba/EditorSize.h>

namespace
{
    constexpr int toolbarHeight = 50;
    constexpr int footerHeight = 32;
    constexpr int earWidth = 38;
    constexpr int knobSlot = 104;

    rba::ActivationStyle activationStyle()
    {
        rba::ActivationStyle s { Theme::bg, Theme::surface, Theme::raised, Theme::line, Theme::text, Theme::muted, Theme::faint,
                                 Theme::amber, Theme::brandTop, Theme::brandBottom, Theme::brandCyan, Theme::ledRed, {} };
        s.drawLogo = [] (juce::Graphics& g, juce::Rectangle<float> area) { drawBrandMark (g, area); };
        return s;
    }

    // Scale labels that match a (possibly skewed) parameter at evenly spaced knob positions.
    juce::StringArray scaleFor (APVTS& s, const char* id, int count, std::function<juce::String (float)> fmt)
    {
        juce::StringArray out;
        auto* p = s.getParameter (id);
        for (int i = 0; i < count; ++i)
            out.add (fmt (p->convertFrom0to1 ((float) i / (float) (count - 1))));
        return out;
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

    juce::String dbText (float db) { return (db >= 0.0f ? "+" : juce::String::fromUTF8 ("\xe2\x88\x92")) + juce::String (std::abs (db), 1); }
}

//==============================================================================
GravityView::GravityView (GravityProcessor& p)
    : processor (p),
      mode       (p.apvts, ParamID::mode,       "Mode",        ChromeKnob::Size::large),
      topologyAttachment (p.apvts, ParamID::topology, topology),
      extKeyAttachment   (p.apvts, ParamID::extKey, extKey),
      threshold  (p.apvts, ParamID::threshold,  "Threshold"),
      ratio      (p.apvts, ParamID::ratio,      "Ratio"),
      attack     (p.apvts, ParamID::attack,     "Attack"),
      release    (p.apvts, ParamID::release,    "Release"),
      detector   (p.apvts, ParamID::detector,   "Peak / Avg"),
      scHpf      (p.apvts, ParamID::scHpf,      "SC HPF"),
      color      (p.apvts, ParamID::color,      "Color"),
      oversample (p.apvts, ParamID::oversample, "Oversample",  ChromeKnob::Size::small),
      mix        (p.apvts, ParamID::mix,        "Mix"),
      makeup     (p.apvts, ParamID::makeup,     "Makeup"),
      autoGainAttachment (p.apvts, ParamID::autoGain, autoGain),
      releaseModeAttachment (*p.apvts.getParameter (ParamID::releaseMode), [this] (float) { updateReleaseControls(); }),
      linkWatch  (*p.apvts.getParameter (ParamID::linkGroup), [this] (float) { updateLinkButton(); }),
      zoneLink   (p.apvts, ParamID::zoneLink,   "Zone Link",   ChromeKnob::Size::small),
      processLfeAttachment (p.apvts, ParamID::processLfe, processLfe),
      lfeWatch   (*p.apvts.getParameter (ParamID::processLfe), [this] (float) { updateImmersive(); }),
      channelMeters (rackMeterStyle()),
      presets (p.apvts, p.history),
      licence (*p.licence),
      licenceBadge (*p.licence, activationStyle())
{
    mode.setScaleLabels ({ "VCA", "Vari-Mu", "Diode", "Discrete", "Digital" });
    threshold.setScaleLabels ({ "-40", "-32", "-24", "-16", "-8", "0" });
    ratio.setScaleLabels ({ "1", "1.5", "2", "3", "4", "6", "10", "20" });
    attack.setScaleLabels ({ ".1", ".3", "1", "3", "10", "30" });
    detector.setScaleLabels ({ "PK", "", "", "", "", "AVG" });
    scHpf.setScaleLabels (scaleFor (p.apvts, ParamID::scHpf, 6, [] (float v) { return v <= 21.0f ? juce::String ("OFF") : juce::String (juce::roundToInt (v / 5.0f) * 5); }));
    color.setScaleLabels ({ "0", "2", "4", "6", "8", "10" });
    mix.setScaleLabels ({ "DRY", "20", "40", "60", "80", "WET" });
    makeup.setScaleLabels ({ "-12", "-3", "+6", "+15", "+24" });

    for (auto* c : std::initializer_list<juce::Component*> { &mode, &grMeter, &glueMeter, &inMeter, &outMeter, &topology, &extKey,
                                                             &threshold, &ratio, &attack, &release, &detector, &scHpf, &color,
                                                             &oversample, &mix, &makeup, &autoRelease, &syncRelease, &autoGain })
        addAndMakeVisible (c);

    mode.slider.setTooltip (juce::String ("VCA: ") + GravityModes::blurb (0) + "\nVari-Mu: " + GravityModes::blurb (1)
                            + "\nDiode: " + GravityModes::blurb (2) + "\nDiscrete: " + GravityModes::blurb (3) + "\nDigital: " + GravityModes::blurb (4));
    topology.setTooltip ("Feed-forward: the detector listens to the input. Tight and exact.\n"
                         "Feedback: the detector listens to the output. Smoother and more forgiving.");
    extKey.setTooltip ("Compress from the host's sidechain input instead of the track");
    threshold.slider.setTooltip ("Level where compression starts");
    ratio.slider.setTooltip ("How strongly the level is reduced above the threshold");
    attack.slider.setTooltip ("Attack in milliseconds. Slower lets the transients through (more punch)");
    release.slider.setTooltip ("Release time. AUTO: program-dependent. SYNC: locks the release to the song tempo");
    autoRelease.setTooltip ("Program-dependent release: quick after short peaks, slow under sustained compression");
    syncRelease.setTooltip ("Release locked to the host tempo. The knob picks the note value");
    detector.slider.setTooltip ("What the compressor reacts to: PEAK (every transient) through AVG (the average level, smoother)");
    scHpf.slider.setTooltip ("Keeps the low end from pushing the compressor (detector only, the sound stays full)");
    color.slider.setTooltip ("Harmonic colour in the voice of the selected mode");
    oversample.slider.setTooltip ("Oversampling of the Color stage (cleaner highs at higher settings)");
    mix.slider.setTooltip ("Blend of the compressed and the original signal (parallel compression)");
    makeup.slider.setTooltip ("Output gain");
    autoGain.setTooltip ("Level-matched listening: the output follows the input level, so you hear the compression and not just louder");

    autoRelease.setClickingTogglesState (false);
    syncRelease.setClickingTogglesState (false);
    autoRelease.onClick = [this] { setReleaseMode (releaseModeShown == 1 ? 0 : 1); };
    syncRelease.onClick = [this] { setReleaseMode (releaseModeShown == 2 ? 0 : 2); };
    releaseModeAttachment.sendInitialUpdate();

    zoneLink.setScaleLabels ({ "0", "50", "100" });
    addAndMakeVisible (linkButton);
    linkButton.setClickingTogglesState (false);
    linkButton.onClick = [this]
    {
        // Step Off -> 1 -> 2 -> 3 -> 4 -> Off.
        auto* param = processor.apvts.getParameter (ParamID::linkGroup);
        const int now = juce::roundToInt (rba::currentValue (processor.apvts, ParamID::linkGroup));
        const int next = (now + 1) % (GainLink::numGroups + 1);
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->convertTo0to1 ((float) next));
        param->endChangeGesture();
    };
    linkButton.setTooltip ("Link: compress together with other Gravity instances set to the same group (1 to 4), "
                           "as if they shared one bus (stems, or an immersive mix spread over several tracks). Click to step Off, 1, 2, 3, 4");
    linkWatch.sendInitialUpdate();
    for (auto* c : std::initializer_list<juce::Component*> { &zoneLink, &processLfe, &channelMeters })
        addChildComponent (c);
    zoneLink.slider.setTooltip ("Zone Link: how tightly the speaker zones (front, surrounds, tops) compress together.\n"
                                "100%: one gain for every speaker, the image never moves. 0%: each zone on its own");
    processLfe.setTooltip ("Process LFE: compress the LFE channel too (as its own zone). Off: the LFE passes untouched");
    updateImmersive();

    // Toolbar
    for (auto* c : std::initializer_list<juce::Component*> { &presets, &undoButton, &redoButton, &resetButton, &helpButton })
        addAndMakeVisible (c);
    undoButton.setTooltip ("Undo (up to 100 steps)");
    redoButton.setTooltip ("Redo");
    resetButton.setTooltip ("Reset everything to the initial state: no processing");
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
#endif

#if ! RBA_IN_RACK
    addAndMakeVisible (licenceBadge);
    licenceBadge.onClick = [this] { showActivation (true); };
    if (! licence.isActivated())
        showActivation (true);
#endif
}

GravityView::~GravityView()
{
    processor.history.removeChangeListener (this);
}

void GravityView::setReleaseMode (int m)
{
    releaseModeAttachment.setValueAsCompleteGesture ((float) m);
}

void GravityView::updateReleaseControls()
{
    const int m = juce::roundToInt (rba::currentValue (processor.apvts, ParamID::releaseMode));
    autoRelease.setToggleState (m == 1, juce::dontSendNotification);
    syncRelease.setToggleState (m == 2, juce::dontSendNotification);
    if (m != releaseModeShown)
    {
        // Sync: the same knob picks a note value. Auto: the knob rests (the release follows the music).
        if (m == 2)
        {
            release.bind (ParamID::syncNote);
            release.setScaleLabels ({ "1/64", "", "", "1/16", "", "", "1/8", "", "", "1/4", "", "1/2", "BAR" });
        }
        else
        {
            if (releaseModeShown == 2 || releaseModeShown < 0)
                release.bind (ParamID::release);
            release.setScaleLabels (scaleFor (processor.apvts, ParamID::release, 6, [] (float v)
                                    { return v >= 1000.0f ? juce::String (v / 1000.0f, 1) + "s" : juce::String (juce::roundToInt (v / 10.0f) * 10); }));
        }
        release.setDimmed (m == 1, "(Auto)");
        releaseModeShown = m;
    }
}

void GravityView::changeListenerCallback (juce::ChangeBroadcaster*)
{
    updateHistoryButtons();
}

void GravityView::updateHistoryButtons()
{
    undoButton.setEnabled (processor.history.canUndo());
    redoButton.setEnabled (processor.history.canRedo());
}

void GravityView::showManual (bool show)
{
    if (! show)
    {
        manual.reset();
        return;
    }
    manual = std::make_unique<ManualPanel>();
    manual->onClose = [this] { juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<GravityView> (this)]
                                                                 { if (safe != nullptr) safe->showManual (false); }); };
    addAndMakeVisible (*manual);
    manual->setBounds (getLocalBounds());
    manual->grabKeyboardFocus();
    if (activation != nullptr)
        activation->toFront (false);
}

void GravityView::showActivation (bool show)
{
    if (! show)
    {
        activation.reset();
        return;
    }
    activation = std::make_unique<rba::ActivationPanel> (licence, activationStyle());
    activation->onClose = [this] { juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<GravityView> (this)]
                                                                     { if (safe != nullptr) safe->showActivation (false); }); };
    addAndMakeVisible (*activation);
    activation->setBounds (getLocalBounds());
}

void GravityView::updateLinkButton()
{
    const int g = juce::roundToInt (rba::currentValue (processor.apvts, ParamID::linkGroup));
    linkButton.setToggleState (g > 0, juce::dontSendNotification);
    linkButton.setButtonText (g > 0 ? "Link " + juce::String (g) : juce::String ("Link"));
}

void GravityView::updateImmersive()
{
    const auto l = processor.busLayout();
    const bool imm = l.isImmersive();
    const bool lfeProcessed = rba::currentValue (processor.apvts, ParamID::processLfe) > 0.5f;
    if (imm != immersive || l.numChannels != shownLayout.numChannels || l.description != shownLayout.description)
    {
        immersive = imm;
        shownLayout = l;
        channelMeters.setLayout (l);
        glueMeter.setVisible (! imm);
        zoneLink.setVisible (imm);
        processLfe.setVisible (imm && l.hasLfe());
        channelMeters.setVisible (imm);
        resized();
    }
    for (int c = 0; c < l.numChannels; ++c)
        channelMeters.setDimmed (c, l.zone[(size_t) c] == rba::immersive::lfe && ! lfeProcessed);
    repaint();
}

void GravityView::poll()
{
    auto& m = processor.meters();
    inMeter.setLevel (m.inputPeak.exchange (0.0f));
    outMeter.setLevel (m.outputPeak.exchange (0.0f));
    grMeter.setValue (m.gainReductionDb.load());

    const float glue = m.glueDb.load(), punch = m.punchLossDb.load();
    glueMeter.setValue ((glue - juce::jmax (0.0f, punch)) / 4.0f);
    glueMeter.setReadout ("glue " + dbText (glue) + " dB   transients " + dbText (-punch) + " dB");

    juce::StringArray readout;
    if (immersive)
    {
        // Gain reduction per zone under the needle; the glue reading moves into the channel window.
        const char* names[] = { "F", "S", "T", "LFE" };
        const bool lfeOn = rba::currentValue (processor.apvts, ParamID::processLfe) > 0.5f;
        for (int z = 0; z < rba::immersive::numZones; ++z)
            if (shownLayout.hasZone (z) && (z != rba::immersive::lfe || lfeOn))
            {
                auto& shown = zoneShown[(size_t) z];
                shown = juce::jmax (m.zoneGrDb[(size_t) z].exchange (0.0f), shown - 0.25f);
                readout.add (juce::String (names[z]) + " " + juce::String (shown, 1));
            }
        channelMeters.setTitle (shownLayout.description + juce::String::fromUTF8 ("  \xc2\xb7  glue ") + dbText (glue)
                                + "  transients " + dbText (-punch));
        float peaks[rba::immersive::maxChannels];
        for (int c = 0; c < shownLayout.numChannels; ++c)
            peaks[c] = m.channelPeak[(size_t) c].exchange (0.0f);
        channelMeters.setLevels (peaks, shownLayout.numChannels);
    }
    if (rba::currentValue (processor.apvts, ParamID::autoGain) > 0.5f)
        readout.add ("auto gain " + dbText (m.autoGainDb.load()) + " dB");
    const int group = juce::roundToInt (rba::currentValue (processor.apvts, ParamID::linkGroup));
    if (group > 0)
    {
        const int others = m.linkMembers.load();
        readout.add (others == 0 ? juce::String ("link " + juce::String (group) + ": alone")
                                 : "link " + juce::String (group) + ": +" + juce::String (others));
    }
    grMeter.setReadout (readout.joinIntoString ("   "));
    if (processor.getTotalNumOutputChannels() != shownLayout.numChannels)
        updateImmersive();   // the host changed the track's format
}

void GravityView::paint (juce::Graphics& g)
{
    g.fillAll (Theme::bg);

    // Toolbar strip.
    auto bar = getLocalBounds().removeFromTop (toolbarHeight).toFloat();
    g.setGradientFill (juce::ColourGradient (Theme::surface, 0.0f, 0.0f, Theme::bg, 0.0f, bar.getBottom(), false));
    g.fillRect (bar);
    drawBrandMark (g, juce::Rectangle<float> (16.0f, 11.0f, 28.0f, 28.0f));
    g.setColour (Theme::text);
    g.setFont (Theme::font (17.0f, true).withExtraKerningFactor (0.28f));
    g.drawText ("GRAVITY", juce::Rectangle<float> (54.0f, 8.0f, 160.0f, 20.0f), juce::Justification::centredLeft, false);
    g.setColour (Theme::brandCyan.withAlpha (0.85f));
    g.setFont (Theme::caps (8.5f, 0.22f));
    g.drawText ("RAZ BURG AUDIOCRAFTS", juce::Rectangle<float> (55.0f, 28.0f, 200.0f, 12.0f), juce::Justification::centredLeft, false);
    g.setColour (Theme::faint);
    g.setFont (Theme::caps (9.5f));
    g.drawText ("PRESET", juce::Rectangle<int> (presets.getX() - 64, presets.getY(), 60, presets.getHeight()).toFloat(), juce::Justification::centredRight, false);

    // The rack unit: ears, brushed faceplate, sections.
    const auto rack = rackArea.toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillRoundedRectangle (rack.translated (0.0f, 4.0f).expanded (2.0f), 6.0f);
    // The rack unit itself is a 3D render (ears, faceplate, recessed sections, bezels); labels go on top.
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.setOpacity (1.0f);
    g.drawImage (Rack::panelImage(), rack, juce::RectanglePlacement::stretchToFit);
    const auto plate = rack.reduced ((float) earWidth, 0.0f);

    // Series name, screen-printed top centre of the plate in the pack's own typeface.
    {
        const auto badge = juce::Rectangle<float> (360.0f, 20.0f).withCentre ({ plate.getCentreX(), plate.getY() + 15.0f });
        g.setColour (juce::Colour (0xff1b1c1e));   // printed in black on the brushed aluminium
        g.setFont (Rack::seriesFont (12.0f).withExtraKerningFactor (0.18f));
        g.drawText ("PRO PARTNER PACK", badge, juce::Justification::centred, false);
    }

    Rack::paintSectionTitle (g, glueSection.toFloat(), immersive ? "Channels & Glue" : "Glue Meter");
    Rack::paintSectionTitle (g, compSection.toFloat(), "Compressor");
    Rack::paintSectionTitle (g, detSection.toFloat(), "Detector");
    Rack::paintSectionTitle (g, colourSection.toFloat(), "Color");
    Rack::paintSectionTitle (g, outSection.toFloat(), "Output");

    // Model name, screen-printed on the left like a unit's front panel.
    {
        auto s = modeSection.toFloat().reduced (16.0f, 12.0f);
        g.setColour (Theme::legend);
        g.setFont (Theme::font (24.0f, true).withExtraKerningFactor (0.30f));
        g.drawText ("GRAVITY", s.removeFromTop (28.0f), juce::Justification::centredLeft, false);
        g.setColour (Theme::scale);
        g.setFont (Theme::caps (9.0f, 0.22f));
        g.drawText (immersive ? "IMMERSIVE BUS COMPRESSOR" : "STEREO BUS COMPRESSOR", s.removeFromTop (14.0f), juce::Justification::centredLeft, false);
        const int m = juce::roundToInt (rba::currentValue (processor.apvts, ParamID::mode));
        g.setColour (Theme::amberInk.withAlpha (0.9f));
        g.setFont (Theme::font (11.0f));
        g.drawFittedText (GravityModes::blurb (m), modeSection.reduced (14, 10).removeFromBottom (30), juce::Justification::centred, 2);
    }

    if (processor.meters().externalKeyMissing.load())
    {
        g.setColour (Theme::amberInk);
        g.setFont (Theme::font (10.5f, true));
        g.drawText ("Route a sidechain in the host", extKey.getBounds().translated (0, extKey.getHeight() + 2).withSizeKeepingCentre (180, 14).toFloat(),
                    juce::Justification::centred, false);
    }

    // Footer: version bottom-left, update notice bottom-right.
    auto footer = getLocalBounds().removeFromBottom (footerHeight).reduced (18, 0).toFloat();
    g.setFont (Theme::caps (9.5f, 0.14f));
    g.setColour (Theme::faint);
    g.drawText (juce::String::fromUTF8 ("RAZ BURG AUDIOCRAFTS  \xc2\xb7  GRAVITY ") + JucePlugin_VersionString, footer, juce::Justification::centredLeft, false);
    if (! update.isVisible())
    {
        g.setFont (Theme::font (11.0f));
        g.drawText (juce::String::fromUTF8 ("Double-click a knob: reset  \xc2\xb7  Shift-drag: fine"), footer, juce::Justification::centredRight, false);
    }
}

void GravityView::resized()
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

    // Top row: mode | gain-reduction meter between the level ladders | balance meter + switches.
    auto top = plate.removeFromTop (252);
    plate.removeFromTop (12);
    modeSection = top.removeFromLeft (300);
    top.removeFromLeft (12);
    glueSection = top.removeFromRight (330);
    top.removeFromRight (12);
    meterSection = top;

    mode.setBounds (modeSection.withTrimmedTop (62).withTrimmedBottom (34).withSizeKeepingCentre (296, 156));
    {
        auto m = meterSection.reduced (14, 14);
        inMeter.setBounds (m.removeFromLeft (60));
        outMeter.setBounds (m.removeFromRight (60));
        grMeter.setBounds (m.reduced (18, 0).withSizeKeepingCentre (juce::jmin (m.getWidth() - 36, 360), m.getHeight()));
    }
    {
        auto gsec = glueSection.reduced (16, 0).withTrimmedTop (30).withTrimmedBottom (12);
        glueMeter.setBounds (gsec.removeFromTop (118).withSizeKeepingCentre (230, 118));
        gsec.removeFromTop (8);
        if (immersive)
        {
            // Channel bars inside the Glue Meter window; Zone Link and LFE join the row.
            channelMeters.setBounds (glueMeter.getBounds().reduced (8, 6));
            auto row = gsec;
            topology.setBounds (row.removeFromLeft (92).withSizeKeepingCentre (92, 92));
            zoneLink.setBounds (row.removeFromLeft (84).withSizeKeepingCentre (84, 96).translated (0, -4));
            processLfe.setBounds (row.removeFromLeft (58).withSizeKeepingCentre (54, 58));
            extKey.setBounds (row.withSizeKeepingCentre (64, 58));
        }
        else
        {
            auto row = gsec.withSizeKeepingCentre (220, gsec.getHeight());
            topology.setBounds (row.removeFromLeft (100).withSizeKeepingCentre (100, 92));
            row.removeFromLeft (20);
            extKey.setBounds (row.removeFromLeft (100).withSizeKeepingCentre (70, 58));
        }
    }

    // Bottom row: compressor | detector | color | output.
    auto bottom = plate;
    compSection = bottom.removeFromLeft (knobSlot * 4 + 24);
    bottom.removeFromLeft (12);
    detSection = bottom.removeFromLeft (knobSlot * 2 + 24);
    bottom.removeFromLeft (12);
    outSection = bottom.removeFromRight (knobSlot * 2 + 24);
    bottom.removeFromRight (12);
    colourSection = bottom;

    auto place = [] (juce::Rectangle<int> area, std::initializer_list<juce::Component*> knobs)
    {
        auto row = area.reduced (12, 0).withTrimmedTop (34).withHeight (128);
        const int w = row.getWidth() / (int) knobs.size();
        for (auto* k : knobs)
            k->setBounds (row.removeFromLeft (w).expanded (14, 0));   // scale labels may reach past the slot
    };
    place (compSection, { &threshold, &ratio, &attack, &release });
    place (detSection, { &detector, &scHpf });
    place (outSection, { &mix, &makeup });
    {
        auto row = colourSection.reduced (8, 0).withTrimmedTop (34);
        color.setBounds (row.removeFromLeft (knobSlot).withHeight (128).expanded (10, 0));
        oversample.setBounds (row.withHeight (110).translated (0, 14));
    }

    // Buttons under their knobs.
    const int buttonY = compSection.getY() + 34 + 136;
    {
        const auto rel = release.getBounds();
        autoRelease.setBounds (rel.getCentreX() - 50, buttonY - 8, 48, 54);
        syncRelease.setBounds (rel.getCentreX() + 2, buttonY - 8, 48, 54);
    }
    autoGain.setBounds (makeup.getBounds().getCentreX() - 34, buttonY - 8, 68, 54);
    linkButton.setBounds (mix.getBounds().getCentreX() - 34, buttonY - 8, 68, 54);
    repaint();
}

juce::String GravityView::layoutJson() const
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
    sections->setProperty ("glue", rect (glueSection.toFloat()));
    sections->setProperty ("comp", rect (compSection.toFloat()));
    sections->setProperty ("det", rect (detSection.toFloat()));
    sections->setProperty ("colour", rect (colourSection.toFloat()));
    sections->setProperty ("out", rect (outSection.toFloat()));
    root->setProperty ("sections", juce::var (sections));
    auto* knobs = new juce::DynamicObject();
    for (auto [name, k] : std::initializer_list<std::pair<const char*, const ChromeKnob*>> {
             { "mode", &mode }, { "threshold", &threshold }, { "ratio", &ratio }, { "attack", &attack }, { "release", &release },
             { "detector", &detector }, { "scHpf", &scHpf }, { "color", &color }, { "oversample", &oversample }, { "mix", &mix }, { "makeup", &makeup } })
        knobs->setProperty (name, rect (k->getDialBounds() + k->getPosition().toFloat()));
    root->setProperty ("knobs", juce::var (knobs));
    auto* parts = new juce::DynamicObject();
    for (auto [name, c] : std::initializer_list<std::pair<const char*, const juce::Component*>> {
             { "grMeter", &grMeter }, { "glueMeter", &glueMeter }, { "inMeter", &inMeter }, { "outMeter", &outMeter },
             { "topology", &topology }, { "extKey", &extKey }, { "autoRelease", &autoRelease }, { "syncRelease", &syncRelease }, { "autoGain", &autoGain } })
        parts->setProperty (name, rect (c->getBounds().toFloat()));
    root->setProperty ("parts", juce::var (parts));
    return juce::JSON::toString (juce::var (root));
}

//==============================================================================
GravityEditor::GravityEditor (GravityProcessor& p)
    : AudioProcessorEditor (p), view (p)
{
    view.setLookAndFeel (&lookAndFeel);
    view.setBounds (0, 0, GravityView::designWidth, GravityView::designHeight);
    addAndMakeVisible (view);

    constexpr double aspect = (double) GravityView::designWidth / (double) GravityView::designHeight;
    setResizable (true, true);
    setResizeLimits (GravityView::designWidth * 6 / 10, GravityView::designHeight * 6 / 10,
                     GravityView::designWidth * 3, GravityView::designHeight * 3);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio (aspect);
    // Opens large (or at the size the user last chose), so knobs and text are easy to read.
    openScale = rba::EditorSize::initialScale ("Gravity", GravityView::designWidth, GravityView::designHeight, 0.6f, 3.0f, p.wrapperType);
    rba::EditorSize::OnScreenCheck::attach (*this, "Gravity");
    setSize (juce::roundToInt (GravityView::designWidth * openScale), juce::roundToInt (GravityView::designHeight * openScale));

    startTimerHz (30);
}

GravityEditor::~GravityEditor()
{
    const float s = (float) getWidth() / (float) GravityView::designWidth;
    if (std::abs (s - openScale) > 0.01f)
        rba::EditorSize::rememberScale ("Gravity", s);
    view.setLookAndFeel (nullptr);
}

void GravityEditor::resized()
{
    const auto scale = (float) getWidth() / (float) GravityView::designWidth;
    view.setTransform (juce::AffineTransform::scale (scale));
    // Remember a size the user picked as soon as they pick it (some hosts keep the window alive when closed).
    if (scale > 0.0f && openScale > 0.0f && std::abs (scale - openScale) > 0.01f)
        rba::EditorSize::rememberScaleSoon ("Gravity", scale);
}
