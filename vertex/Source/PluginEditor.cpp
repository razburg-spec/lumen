#include <rba/ParamValue.h>
#include "PluginEditor.h"
#include <rba/EditorSize.h>

namespace
{
    constexpr int toolbarHeight = 50;
    constexpr int footerHeight = 32;
    constexpr int earWidth = 38;
    constexpr int knobSlot = 96;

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
VertexView::VertexView (VertexProcessor& p)
    : processor (p),
      warmth      (p.apvts, ParamID::warmth,      "Warmth"),
      screen      (p.getEngine(), p.apvts),
      modeAttachment (p.apvts, ParamID::mode, modeSwitch),
      input       (p.apvts, ParamID::input,       "Input"),
      ceiling     (p.apvts, ParamID::ceiling,     "Ceiling"),
      release     (p.apvts, ParamID::release,     "Release"),
      lookahead   (p.apvts, ParamID::lookahead,   "Lookahead"),
      bassProtect (p.apvts, ParamID::bassProtect, "Protect"),
      bassFreq    (p.apvts, ParamID::bassFreq,    "Freq"),
      width       (p.apvts, ParamID::width,       "Width"),
      monoBass    (p.apvts, ParamID::monoBass,    "Mono Bass"),
      oversample  (p.apvts, ParamID::oversample,  "Oversample", ChromeKnob::Size::small),
      renderOs    (p.apvts, ParamID::renderOs,    "Offline",    ChromeKnob::Size::small),
      dither      (p.apvts, ParamID::dither,      "Dither",     ChromeKnob::Size::small),
      truePeakAttachment    (p.apvts, ParamID::truePeak, truePeak),
      autoReleaseAttachment (p.apvts, ParamID::autoRelease, autoRelease),
      softAttachment        (p.apvts, ParamID::soft, soft),
      deltaAttachment       (p.apvts, ParamID::delta, delta),
      levelMatchAttachment  (p.apvts, ParamID::levelMatch, levelMatch),
      phaseAttachment (*p.apvts.getParameter (ParamID::phase), [this] (float) { updatePhaseLamp(); }),
      modeWatch       (*p.apvts.getParameter (ParamID::mode),  [this] (float) { updateModeControls(); }),
      zoneLink    (p.apvts, ParamID::zoneLink,    "Zone Link"),
      processLfeAttachment (p.apvts, ParamID::processLfe, processLfe),
      lfeWatch        (*p.apvts.getParameter (ParamID::processLfe), [this] (float) { updateImmersive(); }),
      channelMeters   (rackMeterStyle()),
      presets (p.apvts, p.history),
      licence (*p.licence),
      licenceBadge (*p.licence, activationStyle())
{
    // Three labels (start, centre, end) keep neighbouring scales apart.
    warmth.setScaleLabels ({ "0", "25", "50", "75", "100" });
    input.setScaleLabels ({ "-12", "+6", "+24" });
    ceiling.setScaleLabels ({ "-12", "-6", "0" });
    release.setScaleLabels ({ "1", "100", "1000" });
    lookahead.setScaleLabels ({ "0", "2.5", "5" });
    bassProtect.setScaleLabels ({ "0", "50", "100" });
    bassFreq.setScaleLabels ({ "60", "120", "250" });
    width.setScaleLabels ({ "0", "100", "200" });
    monoBass.setScaleLabels ({ "OFF", "100", "300" });
    oversample.setScaleLabels ({ "1x", "2x", "4x", "8x", "16x" });
    renderOs.setScaleLabels ({ "=", "8x", "16x", "32x" });
    dither.setScaleLabels ({ "OFF", "24", "20", "16" });
    zoneLink.setScaleLabels ({ "0", "50", "100" });

    for (auto* c : std::initializer_list<juce::Component*> { &modeSwitch, &warmth, &grMeter, &inMeter, &outMeter, &screen,
                                                             &input, &ceiling, &release, &lookahead, &bassProtect, &bassFreq, &width, &monoBass,
                                                             &oversample, &renderOs, &dither, &assist, &truePeak, &autoRelease, &soft,
                                                             &linearPhase, &delta, &levelMatch })
        addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &zoneLink, &processLfe, &channelMeters })
        addChildComponent (c);
    zoneLink.slider.setTooltip ("Zone Link: how tightly the speaker zones (front, surrounds, tops) limit together.\n"
                                "100%: one gain for every channel, the image never moves (best for a master).\n"
                                "0%: each zone on its own, so a loud top layer no longer ducks the front");
    processLfe.setTooltip ("Process LFE: the LFE channel is limited to the ceiling too (as its own zone).\n"
                           "Off: the LFE passes untouched, only delayed to stay in time");

    modeSwitch.setTooltip ("Glass: clean and transparent, nothing added.\nEmber: a valve limiter's warmth and glow, softer knee, slower breath.");
    warmth.slider.setTooltip ("How much valve colour Ember adds (Ember only)");
    input.slider.setTooltip ("Drive into the limiter: this is how loud the master gets");
    ceiling.slider.setTooltip ("Highest level the output may reach (dBTP with True Peak on)");
    truePeak.setTooltip ("True Peak (ITU-R BS.1770): the ceiling also holds between the samples, so the master stays clean after conversion and encoding");
    release.slider.setTooltip ("How fast the limiter lets go. Short: louder, denser. Long: smoother, more open");
    autoRelease.setTooltip ("Program-dependent release: quick after single peaks, slow under dense passages");
    lookahead.slider.setTooltip ("How far ahead the limiter looks, so it can meet each peak gently instead of clipping it");
    soft.setTooltip ("Soft envelope: S-shaped gain curve around each peak (smoothest); off: linear ramp (snappier)");
    assist.setTooltip ("Assistant: play the loudest part of the song for 12 seconds and Vertex proposes a starting point for the target");
    bassProtect.slider.setTooltip ("Bass Protect: on kick hits the low end takes its own share of the limiting, so the kick no longer pumps the mix. Sustained bass is never thinned out");
    bassFreq.slider.setTooltip ("Where Bass Protect splits the low end from the rest");
    width.slider.setTooltip ("Stereo width (100% = unchanged). Widening works above 250 Hz only, stays mono-compatible and keeps the level");
    monoBass.slider.setTooltip ("Folds the stereo low end to mono below this frequency (keeps the sub solid on every system)");
    oversample.slider.setTooltip ("Oversampling while you play (CPU vs. accuracy)");
    renderOs.slider.setTooltip ("Oversampling when the host renders offline (bounce / export). = uses the real-time setting");
    dither.slider.setTooltip ("Dither for the final word length. Use it only on the last plug-in before a 16 or 24 bit export");
    linearPhase.setTooltip ("Linear phase: the oversampling and Bass Protect filters keep every frequency in time (most transparent).\n"
                            "Off: minimum phase, lowest latency for tracking and live use");
    delta.setTooltip ("Delta: listen only to what the limiter takes away");
    levelMatch.setTooltip ("Level Match: takes the Input gain back out, so you judge the limiting and not just louder");

    linearPhase.setClickingTogglesState (false);
    linearPhase.onClick = [this] { phaseAttachment.setValueAsCompleteGesture (linearPhase.getToggleState() ? 1.0f : 0.0f); };
    phaseAttachment.sendInitialUpdate();
    modeWatch.sendInitialUpdate();
    updateImmersive();

    assist.setClickingTogglesState (false);
    assist.onClick = [this]
    {
        auto& a = processor.getEngine().assistant;
        if (a.state.load() == VertexEngine::Assistant::listening)
            a.state = VertexEngine::Assistant::idle;   // cancel
        else
            processor.getEngine().startAssistant();
    };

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

VertexView::~VertexView()
{
    processor.history.removeChangeListener (this);
}

void VertexView::updatePhaseLamp()
{
    linearPhase.setToggleState (rba::currentValue (processor.apvts, ParamID::phase) < 0.5f, juce::dontSendNotification);
}

void VertexView::updateModeControls()
{
    const bool ember = rba::currentValue (processor.apvts, ParamID::mode) > 0.5f;
    warmth.setDimmed (! ember, "(Ember only)");
    repaint();
}

void VertexView::updateImmersive()
{
    const auto l = processor.busLayout();
    const bool imm = l.isImmersive();
    const bool lfeProcessed = rba::currentValue (processor.apvts, ParamID::processLfe) > 0.5f;
    if (imm != immersive || l.numChannels != shownLayout.numChannels || l.description != shownLayout.description)
    {
        immersive = imm;
        shownLayout = l;
        channelMeters.setLayout (l);
        width.setVisible (! imm);
        monoBass.setVisible (! imm);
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

void VertexView::applyAssistant()
{
    auto& a = processor.getEngine().assistant;
    a.state = VertexEngine::Assistant::idle;
    const auto& t = Choices::targets()[(size_t) juce::jlimit (0, (int) Choices::targets().size() - 1,
                                                              juce::roundToInt (rba::currentValue (processor.apvts, ParamID::target)))];
    const auto s = VertexEngine::suggest (t.lufs, t.ceiling, a.inputLufs.load(), a.peakDb.load(), a.lowRatio.load(), a.lraLu.load());
    processor.history.performAsOneStep ([&]
    {
        auto set = [this] (const char* id, float plain)
        {
            auto* prm = processor.apvts.getParameter (id);
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->convertTo0to1 (plain));
            prm->endChangeGesture();
        };
        set (ParamID::input, s.inputDb);
        set (ParamID::ceiling, s.ceilingDb);
        set (ParamID::truePeak, 1.0f);
        set (ParamID::release, s.releaseMs);
        set (ParamID::autoRelease, 1.0f);
        set (ParamID::lookahead, s.lookaheadMs);
        set (ParamID::soft, 1.0f);
        set (ParamID::bassProtect, s.bassProtect);
    });
    processor.meters().resetRequested = true;
    screen.flash ("Assistant: " + s.summary);
}

void VertexView::changeListenerCallback (juce::ChangeBroadcaster*)
{
    updateHistoryButtons();
}

void VertexView::updateHistoryButtons()
{
    undoButton.setEnabled (processor.history.canUndo());
    redoButton.setEnabled (processor.history.canRedo());
}

void VertexView::showManual (bool show)
{
    if (! show)
    {
        manual.reset();
        return;
    }
    manual = std::make_unique<ManualPanel>();
    manual->onClose = [this] { juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<VertexView> (this)]
                                                                 { if (safe != nullptr) safe->showManual (false); }); };
    addAndMakeVisible (*manual);
    manual->setBounds (getLocalBounds());
    manual->grabKeyboardFocus();
    if (activation != nullptr)
        activation->toFront (false);
}

void VertexView::showActivation (bool show)
{
    if (! show)
    {
        activation.reset();
        return;
    }
    activation = std::make_unique<rba::ActivationPanel> (licence, activationStyle());
    activation->onClose = [this] { juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<VertexView> (this)]
                                                                     { if (safe != nullptr) safe->showActivation (false); }); };
    addAndMakeVisible (*activation);
    activation->setBounds (getLocalBounds());
}

void VertexView::poll()
{
    auto& m = processor.meters();
    inMeter.setLevel (m.inputPeak.exchange (0.0f));
    outMeter.setLevel (m.outputPeak.exchange (0.0f));
    grMeter.setValue (m.gainReductionDb.load());
    const float bass = m.bassReductionDb.load();
    if (immersive)
    {
        // Gain reduction per zone under the needle (front, surrounds, tops, LFE when limited).
        juce::StringArray parts;
        const char* names[] = { "F", "S", "T", "LFE" };
        const bool lfeOn = rba::currentValue (processor.apvts, ParamID::processLfe) > 0.5f;
        for (int z = 0; z < rba::immersive::numZones; ++z)
            if (shownLayout.hasZone (z) && (z != rba::immersive::lfe || lfeOn))
                parts.add (juce::String (names[z]) + " " + dbText (-m.zoneReductionDb[(size_t) z].load()));
        if (bass > 0.05f)
            parts.add ("bass " + dbText (-bass));
        grMeter.setReadout (parts.joinIntoString (juce::String::fromUTF8 ("  \xc2\xb7  ")));
        float peaks[rba::immersive::maxChannels];
        for (int c = 0; c < shownLayout.numChannels; ++c)
            peaks[c] = m.channelPeak[(size_t) c].exchange (0.0f);
        channelMeters.setLevels (peaks, shownLayout.numChannels);
    }
    else
        grMeter.setReadout (bass > 0.05f ? "bass " + dbText (-bass) + " dB" : juce::String());
    if (processor.getTotalNumOutputChannels() != shownLayout.numChannels)
        updateImmersive();   // the host changed the track's format

    auto& a = processor.getEngine().assistant;
    if (a.state.load() == VertexEngine::Assistant::done)
        applyAssistant();
    assist.setToggleState (a.state.load() == VertexEngine::Assistant::listening, juce::dontSendNotification);
    screen.refresh();
}

void VertexView::paint (juce::Graphics& g)
{
    g.fillAll (Theme::bg);

    // Toolbar strip.
    auto bar = getLocalBounds().removeFromTop (toolbarHeight).toFloat();
    g.setGradientFill (juce::ColourGradient (Theme::surface, 0.0f, 0.0f, Theme::bg, 0.0f, bar.getBottom(), false));
    g.fillRect (bar);
    drawBrandMark (g, juce::Rectangle<float> (16.0f, 11.0f, 28.0f, 28.0f));
    g.setColour (Theme::text);
    g.setFont (Theme::font (17.0f, true).withExtraKerningFactor (0.28f));
    g.drawText ("VERTEX", juce::Rectangle<float> (54.0f, 8.0f, 160.0f, 20.0f), juce::Justification::centredLeft, false);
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

    // Series name, screen-printed top centre of the plate in the pack's own typeface.
    {
        const auto badge = juce::Rectangle<float> (360.0f, 20.0f).withCentre ({ plate.getCentreX(), plate.getY() + 15.0f });
        g.setColour (juce::Colour (0xff1b1c1e));
        g.setFont (Rack::seriesFont (12.0f).withExtraKerningFactor (0.18f));
        g.drawText ("PRO PARTNER PACK", badge, juce::Justification::centred, false);
    }

    Rack::paintSectionTitle (g, screenSection.toFloat(), "Loudness");
    Rack::paintSectionTitle (g, limitSection.toFloat(), "Limiter");
    Rack::paintSectionTitle (g, bassSection.toFloat(), "Bass Protect");
    Rack::paintSectionTitle (g, stereoSection.toFloat(), immersive ? "Immersive" : "Stereo");
    Rack::paintSectionTitle (g, outSection.toFloat(), "Quality");

    // Model name, screen-printed on the left like a unit's front panel.
    {
        auto s = modeSection.toFloat().reduced (16.0f, 12.0f);
        g.setColour (Theme::legend);
        g.setFont (Theme::font (24.0f, true).withExtraKerningFactor (0.30f));
        g.drawText ("VERTEX", s.removeFromTop (28.0f), juce::Justification::centredLeft, false);
        g.setColour (Theme::scale);
        g.setFont (Theme::caps (9.0f, 0.22f));
        g.drawText ("TRUE PEAK MASTERING LIMITER", s.removeFromTop (14.0f), juce::Justification::centredLeft, false);
        const bool ember = rba::currentValue (processor.apvts, ParamID::mode) > 0.5f;
        g.setColour (Theme::amberInk.withAlpha (0.9f));
        g.setFont (Theme::font (11.0f));
        g.drawFittedText (ember ? "Ember: valve warmth and glow, a softer knee, a slower breath."
                                : "Glass: clean and transparent. Louder, nothing added.",
                          modeSection.reduced (14, 10).removeFromBottom (30), juce::Justification::centred, 2);
    }

    // Phase correlation under the stereo knobs is on the screen; latency readout under Quality.
    {
        g.setColour (Theme::scale.withAlpha (0.8f));
        g.setFont (Theme::font (10.0f));
        const auto params = processor.currentParams();
        const double ms = 1000.0 * processor.getLatencySamples() / juce::jmax (1.0, processor.getSampleRate());
        g.drawText (juce::String (processor.meters().oversamplingInUse.load()) + "x in use  " + juce::String::fromUTF8 ("\xc2\xb7") + "  latency "
                        + juce::String (ms, 1) + " ms",
                    outSection.toFloat().removeFromBottom (18.0f).translated (0.0f, -2.0f), juce::Justification::centred, false);
        juce::ignoreUnused (params);
    }

    // Footer: version bottom-left, update notice bottom-right.
    auto footer = getLocalBounds().removeFromBottom (footerHeight).reduced (18, 0).toFloat();
    g.setFont (Theme::caps (9.5f, 0.14f));
    g.setColour (Theme::faint);
    g.drawText (juce::String::fromUTF8 ("RAZ BURG AUDIOCRAFTS  \xc2\xb7  VERTEX ") + JucePlugin_VersionString, footer, juce::Justification::centredLeft, false);
    if (! update.isVisible())
    {
        g.setFont (Theme::font (11.0f));
        g.drawText (juce::String::fromUTF8 ("Double-click a knob: reset  \xc2\xb7  Shift-drag: fine  \xc2\xb7  Click the screen: restart the meter"), footer, juce::Justification::centredRight, false);
    }
}

void VertexView::resized()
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

    // Top row: mode | gain-reduction meter between the level ladders | loudness screen.
    auto top = plate.removeFromTop (252);
    plate.removeFromTop (12);
    modeSection = top.removeFromLeft (250);
    top.removeFromLeft (12);
    screenSection = top.removeFromRight (446);
    top.removeFromRight (12);
    meterSection = top;

    {
        auto row = modeSection.withTrimmedTop (60).withTrimmedBottom (38).reduced (10, 0);
        modeSwitch.setBounds (row.removeFromLeft (100).withSizeKeepingCentre (100, 92));
        warmth.setBounds (row.withSizeKeepingCentre (juce::jmin (row.getWidth(), 124), 128).translated (0, 4));
    }
    {
        auto m = meterSection.reduced (14, 14);
        inMeter.setBounds (m.removeFromLeft (56));
        outMeter.setBounds (m.removeFromRight (56));
        grMeter.setBounds (m.reduced (12, 0).withSizeKeepingCentre (juce::jmin (m.getWidth() - 24, 320), m.getHeight()));
    }
    screen.setBounds (screenSection.reduced (14, 0).withTrimmedTop (32).withTrimmedBottom (14));

    // Bottom row: limiter | bass protect | stereo | quality.
    auto bottom = plate;
    limitSection = bottom.removeFromLeft (knobSlot * 4 + 24);
    bottom.removeFromLeft (12);
    bassSection = bottom.removeFromLeft (knobSlot * 2 + 24);
    bottom.removeFromLeft (12);
    stereoSection = bottom.removeFromLeft (knobSlot * 2 + 24);
    bottom.removeFromLeft (12);
    outSection = bottom;

    auto place = [] (juce::Rectangle<int> area, std::initializer_list<juce::Component*> knobs)
    {
        auto row = area.reduced (12, 0).withTrimmedTop (34).withHeight (128);
        const int w = row.getWidth() / (int) knobs.size();
        for (auto* k : knobs)
            k->setBounds (row.removeFromLeft (w).expanded (14, 0));   // scale labels may reach past the slot
    };
    place (limitSection, { &input, &ceiling, &release, &lookahead });
    place (bassSection, { &bassProtect, &bassFreq });
    place (stereoSection, { &width, &monoBass });
    {
        // Immersive: Zone Link where Width sits, the channel bars over the Mono Bass slot and beyond.
        zoneLink.setBounds (width.getBounds());
        auto bars = stereoSection.reduced (14, 0).withTrimmedTop (34).withTrimmedBottom (14);
        bars.removeFromLeft (width.getRight() - stereoSection.getX() - 14 - 6);
        channelMeters.setBounds (bars);
    }
    {
        auto row = outSection.reduced (8, 0).withTrimmedTop (36).withHeight (110);
        const int w = row.getWidth() / 3;
        oversample.setBounds (row.removeFromLeft (w));
        renderOs.setBounds (row.removeFromLeft (w));
        dither.setBounds (row);
    }

    // Buttons under their knobs.
    const int buttonY = limitSection.getY() + 34 + 136 - 8;
    auto under = [buttonY] (juce::Component& b, const juce::Component& knob, int w = 64)
    {
        b.setBounds (knob.getBounds().getCentreX() - w / 2, buttonY, w, 54);
    };
    under (assist, input);
    under (truePeak, ceiling, 70);
    under (autoRelease, release);
    under (soft, lookahead);
    under (processLfe, zoneLink, 86);
    {
        const int w = outSection.getWidth() / 3;
        const int x0 = outSection.getX() + (outSection.getWidth() - 3 * w) / 2;
        linearPhase.setBounds (x0 + 0 * w + (w - 82) / 2, buttonY - 12, 82, 54);
        delta.setBounds       (x0 + 1 * w + (w - 64) / 2, buttonY - 12, 64, 54);
        levelMatch.setBounds  (x0 + 2 * w + (w - 76) / 2, buttonY - 12, 76, 54);
    }
    repaint();
}

juce::String VertexView::layoutJson() const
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
    sections->setProperty ("limit", rect (limitSection.toFloat()));
    sections->setProperty ("bass", rect (bassSection.toFloat()));
    sections->setProperty ("stereo", rect (stereoSection.toFloat()));
    sections->setProperty ("out", rect (outSection.toFloat()));
    root->setProperty ("sections", juce::var (sections));
    auto* knobs = new juce::DynamicObject();
    for (auto [name, k] : std::initializer_list<std::pair<const char*, const ChromeKnob*>> {
             { "warmth", &warmth }, { "input", &input }, { "ceiling", &ceiling }, { "release", &release }, { "lookahead", &lookahead },
             { "bassProtect", &bassProtect }, { "bassFreq", &bassFreq }, { "width", &width }, { "monoBass", &monoBass },
             { "oversample", &oversample }, { "renderOs", &renderOs }, { "dither", &dither } })
        knobs->setProperty (name, rect (k->getDialBounds() + k->getPosition().toFloat()));
    root->setProperty ("knobs", juce::var (knobs));
    auto* parts = new juce::DynamicObject();
    for (auto [name, c] : std::initializer_list<std::pair<const char*, const juce::Component*>> {
             { "grMeter", &grMeter }, { "inMeter", &inMeter }, { "outMeter", &outMeter }, { "screen", &screen }, { "modeSwitch", &modeSwitch } })
        parts->setProperty (name, rect (c->getBounds().toFloat()));
    root->setProperty ("parts", juce::var (parts));
    auto* buttons = new juce::DynamicObject();
    for (auto [name, c] : std::initializer_list<std::pair<const char*, const juce::Component*>> {
             { "assist", &assist }, { "truePeak", &truePeak }, { "autoRelease", &autoRelease }, { "soft", &soft },
             { "linearPhase", &linearPhase }, { "delta", &delta }, { "levelMatch", &levelMatch } })
        buttons->setProperty (name, rect (c->getBounds().toFloat()));
    root->setProperty ("buttons", juce::var (buttons));
    return juce::JSON::toString (juce::var (root));
}

//==============================================================================
VertexEditor::VertexEditor (VertexProcessor& p)
    : AudioProcessorEditor (p), view (p)
{
    view.setLookAndFeel (&lookAndFeel);
    view.setBounds (0, 0, VertexView::designWidth, VertexView::designHeight);
    addAndMakeVisible (view);

    constexpr double aspect = (double) VertexView::designWidth / (double) VertexView::designHeight;
    setResizable (true, true);
    setResizeLimits (VertexView::designWidth * 6 / 10, VertexView::designHeight * 6 / 10,
                     VertexView::designWidth * 3, VertexView::designHeight * 3);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio (aspect);
    // Opens large (or at the size the user last chose), so knobs and text are easy to read.
    openScale = rba::EditorSize::initialScale ("Vertex", VertexView::designWidth, VertexView::designHeight, 0.6f, 3.0f, p.wrapperType);
    rba::EditorSize::OnScreenCheck::attach (*this, "Vertex");
    setSize (juce::roundToInt (VertexView::designWidth * openScale), juce::roundToInt (VertexView::designHeight * openScale));

    startTimerHz (30);
}

VertexEditor::~VertexEditor()
{
    const float s = (float) getWidth() / (float) VertexView::designWidth;
    if (std::abs (s - openScale) > 0.01f)
        rba::EditorSize::rememberScale ("Vertex", s);
    view.setLookAndFeel (nullptr);
}

void VertexEditor::resized()
{
    const auto scale = (float) getWidth() / (float) VertexView::designWidth;
    view.setTransform (juce::AffineTransform::scale (scale));
    // Remember a size the user picked as soon as they pick it (some hosts keep the window alive when closed).
    if (scale > 0.0f && openScale > 0.0f && std::abs (scale - openScale) > 0.01f)
        rba::EditorSize::rememberScaleSoon ("Vertex", scale);
}
