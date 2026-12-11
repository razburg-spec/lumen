#include <rba/ParamValue.h>
#include "PluginEditor.h"
#include <rba/EditorSize.h>

namespace
{
    namespace C = Obsidian::Colours;

    constexpr int toolbarHeight = 50;
    constexpr int footerHeight = 30;
    constexpr int earWidth = 58;

    rba::ActivationStyle activationStyle()
    {
        rba::ActivationStyle s { Theme::bg, Theme::surface, Theme::raised, Theme::line, Theme::text, Theme::muted, Theme::faint,
                                 Theme::accent, Theme::brandTop, Theme::brandBottom, Theme::brandCyan, Theme::warning, {}, {} };
        s.drawLogo = [] (juce::Graphics& g, juce::Rectangle<float> area) { Obsidian::brandMark (g, area); };
        // The series' rectangular 3D keys, also for Activate and the activation screen.
        s.paintButtonBody = [] (juce::Graphics& g, juce::Rectangle<float> r, bool highlighted, bool down, bool lit, juce::Colour)
        {
            return Obsidian::paintKey (g, r, highlighted, down, lit);
        };
        return s;
    }

    void setParam (juce::AudioProcessorValueTreeState& s, const char* id, float plain)
    {
        auto* p = s.getParameter (id);
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (plain));
        p->endChangeGesture();
    }

    // Small spaced caps title over a pocket of the faceplate.
    void pocketTitle (juce::Graphics& g, juce::Rectangle<int> pocket, const juce::String& text, const juce::String& right = {})
    {
        auto r = juce::Rectangle<float> ((float) pocket.getX() + 16.0f, (float) pocket.getY() + 9.0f, (float) pocket.getWidth() - 32.0f, 14.0f);
        g.setColour (C::muted);
        Obsidian::drawTracked (g, text, r, Obsidian::semi (10.0f), 0.24f, juce::Justification::centredLeft);
        if (right.isNotEmpty())
        {
            g.setColour (C::faint);
            g.setFont (Obsidian::medium (11.0f));
            g.drawText (right, r, juce::Justification::centredRight, false);
        }
    }
}

//==============================================================================
VelumView::VelumView (VelumProcessor& p)
    : processor (p),
      screen (p.getEngine(), p.apvts, [&p] { return p.getSampleRate(); }),
      modeSelect  (p.apvts, ParamID::mode,  { "SINGLE", "DUAL", "SENSE" }),
      phaseSelect (p.apvts, ParamID::phase, { "ZERO", "NATURAL", "LINEAR" }),
      listenAttachment (p.apvts, ParamID::listen, listen),
      wideAttachment   (p.apvts, ParamID::wide, wide),
      stereoAttachment (*p.apvts.getParameter (ParamID::stereo), [this] (float v) { midSide.setToggleState (v > 0.5f, juce::dontSendNotification); }),
      modeWatch        (*p.apvts.getParameter (ParamID::mode),   [this] (float) { updateModeControls(); }),
      amount      (p.apvts, ParamID::amount,      "Amount",    Knob::Size::big),
      singleFreq  (p.apvts, ParamID::singleFreq,  "Freq",      Knob::Size::mini),
      singleWidth (p.apvts, ParamID::singleWidth, "Width",     Knob::Size::mini),
      singleRange (p.apvts, ParamID::singleRange, "Range",     Knob::Size::mini),
      shFreq      (p.apvts, ParamID::shFreq,      "Sh Freq",   Knob::Size::mini),
      shWidth     (p.apvts, ParamID::shWidth,     "Sh Width",  Knob::Size::mini),
      shRange     (p.apvts, ParamID::shRange,     "Sh Range",  Knob::Size::mini),
      sFreq       (p.apvts, ParamID::sFreq,       "S Freq",    Knob::Size::mini),
      sWidth      (p.apvts, ParamID::sWidth,      "S Width",   Knob::Size::mini),
      sRange      (p.apvts, ParamID::sRange,      "S Range",   Knob::Size::mini),
      senseRange  (p.apvts, ParamID::senseRange,  "Range",     Knob::Size::mini),
      speed       (p.apvts, ParamID::speed,       "Speed"),
      character   (p.apvts, ParamID::character,   "Character"),
      follow      (p.apvts, ParamID::follow,      "Follow"),
      lookahead   (p.apvts, ParamID::lookahead,   "Lookahead"),
      mix         (p.apvts, ParamID::mix,         "Mix"),
      output      (p.apvts, ParamID::output,      "Output"),
      presets (p.apvts, p.history),
      licence (*p.licence),
      licenceBadge (*p.licence, activationStyle())
{
    amount.setCaption ("how hard sibilance is tamed");
    speed.setValueText ([] (float v) { return v < 34.0f ? "fast" : (v > 66.0f ? "smooth" : juce::String (juce::roundToInt (v)) + " %"); });
    character.setValueText ([] (float v) { return v < 34.0f ? "soft" : (v > 66.0f ? "precise" : juce::String (juce::roundToInt (v)) + " %"); });

    for (auto* c : std::initializer_list<juce::Component*> { &screen, &modeSelect, &phaseSelect, &learn, &listen, &midSide, &wide, &toDual,
                                                             &amount, &singleFreq, &singleWidth, &singleRange, &shFreq, &shWidth, &shRange,
                                                             &sFreq, &sWidth, &sRange, &senseRange, &speed, &character, &follow, &lookahead,
                                                             &mix, &output })
        addAndMakeVisible (c);

    // Tooltips
    modeSelect.setTooltip ("Single: one band you set yourself.\nDual: two bands, Sh (lower) and S (higher).\n"
                           "Sense: Velum learns the singer and places up to six narrow bands on its own.");
    learn.setTooltip ("Learn: play 10-20 seconds of the vocal and Velum maps where this singer's sibilance lives.\n"
                      "Right-click: copy the learned bands to Dual or Single.");
    amount.slider.setTooltip ("How hard sibilance is reduced. 0 % = nothing happens. Detection is relative to the voice, so it works at any level");
    screen.setTooltip ("Grey: input spectrum. Rose: output. The rose curve is what Velum takes away right now.\n"
                       "Single / Dual: drag a node (left-right = frequency, up-down = depth, wheel = width).\n"
                       "Sense: drag a node left-right to move that band; double-click puts it back where Learn placed it.\n"
                       "Right-click a node: Solo / Bypass that band. Alt-click: Solo");
    listen.setTooltip ("Delta: hear only what Velum removes, in every mode.\n"
                       "Together with a band's Solo: hear only what that band removes");
    midSide.setTooltip ("Mid / Side: treat the centre and the sides separately (off: both channels linked)");
    wide.setTooltip ("Wide: on each sibilant, turn the whole voice down instead of only the band (a classic broadband de-esser)");
    toDual.setTooltip ("Copy the learned map to Dual: the strongest Sh and S regions become the two bands");
    phaseSelect.setTooltip ("ZERO: no latency, for tracking.\nNATURAL: a short look-ahead, smooth and musical.\n"
                            "LINEAR: linear-phase bands, the most transparent (more latency)");
    singleFreq.slider.setTooltip ("Centre of the band");
    singleWidth.slider.setTooltip ("Width of the band in octaves");
    singleRange.slider.setTooltip ("Deepest cut the band may make");
    shFreq.slider.setTooltip ("Sh band: the lower, darker sibilants (sh, ch, j)");
    sFreq.slider.setTooltip ("S band: the bright, sharp sibilants (s, z, t)");
    senseRange.slider.setTooltip ("Deepest cut of the strongest learned band (the others scale with it)");
    speed.slider.setTooltip ("How fast each band grabs and lets go. Fast: catches every edge. Smooth: rounder, more natural");
    character.slider.setTooltip ("Soft: gentle, wide knee. Precise: firm and surgical, only the excess is taken");
    follow.slider.setTooltip ("How far each band may move (up to a third of an octave) to track the sibilant's real peak");
    lookahead.slider.setTooltip ("How far ahead Velum looks so it meets each sibilant on time (not used with ZERO)");
    mix.slider.setTooltip ("Blend with the untreated signal");
    output.slider.setTooltip ("Output level");

    for (int b = 0; b < VelumEngine::maxBands; ++b)
    {
        soloKeys[(size_t) b] = std::make_unique<Pill> ("S");
        bypassKeys[(size_t) b] = std::make_unique<Pill> ("Off");
        auto& so = *soloKeys[(size_t) b];
        auto& by = *bypassKeys[(size_t) b];
        so.setClickingTogglesState (true);
        by.setClickingTogglesState (true);
        so.setTooltip ("Solo: hear only this band (the part of the voice it works on).\n"
                       "With Delta on: hear only what this band removes. Several bands can be soloed together");
        by.setTooltip ("Bypass: this band stops cutting, the other bands keep working");
        bandKeyAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, ParamID::solo (b), so));
        bandKeyAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, ParamID::bypass (b), by));
        so.onStateChange = by.onStateChange = [this] { screen.repaint(); };
        addChildComponent (so);
        addChildComponent (by);
    }

    listen.setClickingTogglesState (true);   // Delta and Wide are on/off keys (the attachment only follows the toggle)
    wide.setClickingTogglesState (true);
    midSide.setClickingTogglesState (false);
    midSide.onClick = [this] { stereoAttachment.setValueAsCompleteGesture (midSide.getToggleState() ? 0.0f : 1.0f); };
    stereoAttachment.sendInitialUpdate();

    learn.setClickingTogglesState (false);
    learn.onClick = [this]
    {
        if (std::exchange (learnPopup, false))
            return;   // right-click opened the menu instead
        learnClicked();
    };
    learn.addMouseListener (this, false);
    toDual.onClick = [this] { copyMapTo (1); };

    modeWatch.sendInitialUpdate();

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

#if ! RBA_IN_RACK
    addChildComponent (update);
    update.onVisibilityChanged = [this] { resized(); repaint(); };
    // Test builds (evaluation off) cannot be activated on the site yet: no Activate badge, no panel.
    addChildComponent (licenceBadge);
    licenceBadge.setVisible (RBA_EVALUATION_GAPS);
    licenceBadge.onClick = [this] { showActivation (true); };
    if (RBA_EVALUATION_GAPS && ! licence.isActivated())
        showActivation (true);
#endif
}

VelumView::~VelumView()
{
    processor.history.removeChangeListener (this);
}

int VelumView::mode() const
{
    return juce::jlimit (0, 2, juce::roundToInt (rba::currentValue (processor.apvts, ParamID::mode)));
}

void VelumView::updateModeControls()
{
    const int m = mode();
    for (auto* k : { &singleFreq, &singleWidth, &singleRange })
        k->setVisible (m == 0);
    wide.setVisible (m == 0);
    for (auto* k : { &shFreq, &shWidth, &shRange, &sFreq, &sWidth, &sRange })
        k->setVisible (m == 1);
    senseRange.setVisible (m == 2);
    toDual.setVisible (m == 2);
    layoutBandKeys();
    repaint();
}

void VelumView::learnClicked()
{
    auto& e = processor.getEngine();
    if (e.learnState.load() == VelumEngine::learnListening)
        e.cancelLearn();
    else
        e.startLearn();
}

void VelumView::showLearnMenu()
{
    const bool has = processor.getEngine().map().valid();
    juce::PopupMenu menu;
    menu.addItem (1, processor.getEngine().learnState.load() == VelumEngine::learnListening ? "Cancel Learn" : "Learn again");
    menu.addSeparator();
    menu.addItem (2, "Copy learned bands to Dual", has);
    menu.addItem (3, "Copy strongest band to Single", has);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&learn),
                        [safe = juce::Component::SafePointer<VelumView> (this)] (int r)
                        {
                            if (safe == nullptr) return;
                            if (r == 1) safe->learnClicked();
                            if (r == 2) safe->copyMapTo (1);
                            if (r == 3) safe->copyMapTo (0);
                        });
}

void VelumView::copyMapTo (int targetMode)
{
    const auto map = processor.getEngine().map();
    if (! map.valid())
        return;

    // Strongest band overall, and the strongest below / above 5.5 kHz for Sh / S.
    int best = 0, bestSh = -1, bestS = -1;
    for (int i = 0; i < map.numBands; ++i)
    {
        const auto& b = map.bands[(size_t) i];
        if (b.rangeDb > map.bands[(size_t) best].rangeDb) best = i;
        if (b.freq < 5500.0f) { if (bestSh < 0 || b.rangeDb > map.bands[(size_t) bestSh].rangeDb) bestSh = i; }
        else                  { if (bestS < 0  || b.rangeDb > map.bands[(size_t) bestS].rangeDb)  bestS = i; }
    }

    const float range = rba::currentValue (processor.apvts, ParamID::senseRange);
    processor.history.performAsOneStep ([&]
    {
        auto& s = processor.apvts;
        if (targetMode == 0)
        {
            const auto& b = map.bands[(size_t) best];
            setParam (s, ParamID::singleFreq, b.freq);
            setParam (s, ParamID::singleWidth, juce::jlimit (0.2f, 2.0f, b.octaves));
            setParam (s, ParamID::singleRange, range);
            setParam (s, ParamID::mode, 0.0f);
        }
        else
        {
            if (bestSh >= 0)
            {
                const auto& b = map.bands[(size_t) bestSh];
                setParam (s, ParamID::shFreq, juce::jlimit (2000.0f, 8000.0f, b.freq));
                setParam (s, ParamID::shWidth, juce::jlimit (0.2f, 2.0f, b.octaves));
                setParam (s, ParamID::shRange, range * juce::jlimit (0.4f, 1.0f, b.rangeDb));
            }
            if (bestS >= 0)
            {
                const auto& b = map.bands[(size_t) bestS];
                setParam (s, ParamID::sFreq, juce::jlimit (4000.0f, 16000.0f, b.freq));
                setParam (s, ParamID::sWidth, juce::jlimit (0.2f, 2.0f, b.octaves));
                setParam (s, ParamID::sRange, range * juce::jlimit (0.4f, 1.0f, b.rangeDb));
            }
            setParam (s, ParamID::mode, 1.0f);
        }
    });
}

void VelumView::mouseDown (const juce::MouseEvent& e)
{
    if (e.eventComponent == &learn && e.mods.isPopupMenu())
    {
        learnPopup = true;
        showLearnMenu();
    }
}

void VelumView::changeListenerCallback (juce::ChangeBroadcaster*)
{
    updateHistoryButtons();
}

void VelumView::updateHistoryButtons()
{
    undoButton.setEnabled (processor.history.canUndo());
    redoButton.setEnabled (processor.history.canRedo());
}

void VelumView::showManual (bool show)
{
    if (! show)
    {
        manual.reset();
        return;
    }
    manual = std::make_unique<ManualPanel>();
    manual->onClose = [this] { juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<VelumView> (this)]
                                                                 { if (safe != nullptr) safe->showManual (false); }); };
    addAndMakeVisible (*manual);
    manual->setBounds (getLocalBounds());
    manual->grabKeyboardFocus();
    if (activation != nullptr)
        activation->toFront (false);
}

void VelumView::showActivation (bool show)
{
    if (! show)
    {
        activation.reset();
        return;
    }
    activation = std::make_unique<rba::ActivationPanel> (licence, activationStyle());
    activation->onClose = [this] { juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<VelumView> (this)]
                                                                     { if (safe != nullptr) safe->showActivation (false); }); };
    addAndMakeVisible (*activation);
    activation->setBounds (getLocalBounds());
}

void VelumView::poll()
{
    auto& e = processor.getEngine();
    const int ls = e.learnState.load();
    const bool listening = ls == VelumEngine::learnListening;
    learn.alwaysLit = listening;
    learn.progress = listening ? e.learnProgress.load() : -1.0f;
    learn.setButtonText (listening ? "Cancel" : (e.mapValid.load() ? "Re-learn" : "Learn"));
    learn.repaint();
    toDual.setEnabled (e.mapValid.load());
    if (ls != shownLearnState)
    {
        shownLearnState = ls;
        repaint (bandPocket);
    }
    if (mode() == 2)
        for (int b = 0; b < VelumEngine::maxBands; ++b)
        {
            const float v = processor.apvts.getRawParameterValue (ParamID::senseShift (b))->load();
            if (std::exchange (shownShift[(size_t) b], v) != v)
                repaint (bandPocket);
        }
    if (mode() == 2 && senseMap().numBands != shownSenseBands)
    {
        layoutBandKeys();
        repaint (bandPocket);
    }
    screen.refresh();
}

//==============================================================================
void VelumView::paintFallbackPanel (juce::Graphics& g)
{
    // Vector stand-in for the 3D faceplate (used when the render is missing).
    const auto unit = plateArea.toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (unit.translated (0.0f, 5.0f), 8.0f);

    // Ears: brushed metal with two rack slots, and a U-handle.
    for (auto ear : { unit.withWidth ((float) earWidth), unit.withLeft (unit.getRight() - (float) earWidth) })
    {
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3c42), ear.getX(), 0.0f, juce::Colour (0xff1c1d21), ear.getRight(), 0.0f, false));
        g.fillRoundedRectangle (ear, 6.0f);
        for (float fy : { 0.08f, 0.92f })
        {
            const auto slot = juce::Rectangle<float> (22.0f, 12.0f).withCentre ({ ear.getCentreX(), ear.getY() + ear.getHeight() * fy });
            g.setColour (juce::Colour (0xff0a0a0c));
            g.fillRoundedRectangle (slot, 6.0f);
            const auto head = juce::Rectangle<float> (16.0f, 16.0f).withCentre (slot.getCentre());
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xffc9ccd2), head.getX(), head.getY(), juce::Colour (0xff55585f), head.getRight(), head.getBottom(), false));
            g.fillEllipse (head);
            g.setColour (juce::Colour (0xff2a2b30));
            g.drawLine (head.getCentreX() - 5.0f, head.getCentreY(), head.getCentreX() + 5.0f, head.getCentreY(), 2.0f);
            g.drawLine (head.getCentreX(), head.getCentreY() - 5.0f, head.getCentreX(), head.getCentreY() + 5.0f, 2.0f);
        }
        const auto handle = ear.reduced (14.0f, ear.getHeight() * 0.2f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffd8dbe0), handle.getX(), 0.0f, juce::Colour (0xff6a6d74), handle.getRight(), 0.0f, false));
        g.fillRoundedRectangle (handle, handle.getWidth() * 0.5f);
        g.setColour (juce::Colour (0xff2a2b2f));
        g.fillRoundedRectangle (handle.reduced (8.0f, 22.0f), 4.0f);
    }

    // Glass faceplate.
    const auto plate = unit.reduced ((float) earWidth - 2.0f, 0.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff16171c), plate.getX(), plate.getY(), juce::Colour (0xff070709), plate.getX(), plate.getBottom(), false));
    g.fillRect (plate);
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.drawHorizontalLine ((int) plate.getY() + 1, plate.getX(), plate.getRight());

    for (auto pocket : { screenPocket, bandPocket, sidePocket, mainPocket })
    {
        const auto p = pocket.toFloat();
        g.setColour (C::well);
        g.fillRoundedRectangle (p, 10.0f);
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.drawRoundedRectangle (p.reduced (0.5f), 10.0f, 1.0f);
    }
}

void VelumView::paint (juce::Graphics& g)
{
    g.fillAll (Theme::bg);

    // Toolbar strip.
    auto bar = getLocalBounds().removeFromTop (toolbarHeight).toFloat();
    g.setGradientFill (juce::ColourGradient (Theme::surface, 0.0f, 0.0f, Theme::bg, 0.0f, bar.getBottom(), false));
    g.fillRect (bar);
    Obsidian::brandMark (g, juce::Rectangle<float> (16.0f, 11.0f, 28.0f, 28.0f));
    g.setColour (Theme::text);
    Obsidian::drawTracked (g, "VELUM", juce::Rectangle<float> (54.0f, 8.0f, 160.0f, 20.0f), Obsidian::semi (16.0f), 0.28f, juce::Justification::centredLeft);
    g.setColour (Theme::brandCyan.withAlpha (0.85f));
    Obsidian::drawTracked (g, "RAZ BURG AUDIOCRAFTS", juce::Rectangle<float> (55.0f, 28.0f, 200.0f, 12.0f), Obsidian::semi (8.5f), 0.22f, juce::Justification::centredLeft);
    g.setColour (Theme::faint);
    g.setFont (Theme::caps (9.5f));
    g.drawText ("PRESET", juce::Rectangle<int> (presets.getX() - 64, presets.getY(), 60, presets.getHeight()).toFloat(), juce::Justification::centredRight, false);

    // The unit: a 3D render of the black glass faceplate in its rack frame (shared/obsidian/render3d).
    auto panel = Obsidian::image ("panel_jpg");
    if (panel.isValid())
    {
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (plateArea.toFloat().translated (0.0f, 4.0f).expanded (2.0f), 6.0f);
        // 0.55: the opacity the panel always had (it inherited the shadow colour's alpha); keeps the look.
        Obsidian::drawSharp (g, "panel_jpg", plateArea.toFloat(), 0.55f);
    }
    else
    {
        paintFallbackPanel (g);
    }

    Obsidian::paintSeriesBadge (g, badgeArea.toFloat());
    Obsidian::paintBrandHeader (g, headerArea.toFloat(), "VELUM", "Smart De-Esser");

    // Pocket titles.
    const int m = mode();
    {
        juce::String title, right;
        if (m == 0)      { title = "SINGLE BAND"; right = "one band, set by hand"; }
        else if (m == 1) { title = "DUAL BAND"; right = "Sh: the lower sibilants  /  S: the bright ones"; }
        else
        {
            title = "SENSE";
            const auto map = processor.getEngine().map();
            right = map.valid() ? juce::String (map.numBands) + (map.numBands == 1 ? " band" : " bands") + " learned from this voice"
                                : "general map until it learns the voice";
        }
        pocketTitle (g, bandPocket, title, right);
    }
    pocketTitle (g, mainPocket, "DYNAMICS", "");
    {
        // Sense: list the learned bands between the Range knob and Copy to Dual.
        if (m == 2)
        {
            const auto map = senseMap();
            const bool learned = processor.getEngine().mapValid.load();
            for (int i = 0; i < map.numBands; ++i)
            {
                auto b = map.bands[(size_t) i];
                b.freq *= std::pow (2.0f, processor.apvts.getRawParameterValue (ParamID::senseShift (i))->load() / 12.0f);
                const bool off = bypassKeys[(size_t) i]->getToggleState();
                auto cell = senseCell (i, map.numBands);
                g.setColour (C::glass);
                g.fillRoundedRectangle (cell, 8.0f);
                g.setColour (C::accent.withAlpha ((learned ? 0.25f + 0.55f * b.rangeDb : 0.18f) * (off ? 0.4f : 1.0f)));
                g.drawRoundedRectangle (cell.reduced (0.5f), 8.0f, 1.0f);
                auto t = cell.reduced (6.0f, 5.0f);
                g.setColour (off ? C::faint : C::accent);
                Obsidian::drawTracked (g, VelumEngine::bandName (b.freq).toUpperCase(), t.removeFromTop (14.0f), Obsidian::semi (10.5f), 0.2f, juce::Justification::centred);
                g.setColour (off ? C::faint : C::text);
                g.setFont (Obsidian::medium (12.0f));
                g.drawText (b.freq >= 10000.0f ? juce::String (b.freq / 1000.0f, 1) + "k" : juce::String (b.freq / 1000.0f, 2) + "k",
                            t.removeFromTop (16.0f), juce::Justification::centred, false);
                // weight bar
                auto bar2 = t.removeFromTop (12.0f).reduced (6.0f, 4.0f);
                g.setColour (C::line);
                g.fillRoundedRectangle (bar2, 2.0f);
                g.setColour (off ? C::faint : C::accent);
                g.fillRoundedRectangle (bar2.withWidth (bar2.getWidth() * juce::jlimit (0.05f, 1.0f, b.rangeDb)), 2.0f);
            }
        }
    }

    // Under the phase selector: latency.
    {
        g.setColour (C::muted);
        Obsidian::drawTracked (g, "PHASE", phaseSelect.getBounds().toFloat().translated (0.0f, -22.0f).withHeight (16.0f),
                               Obsidian::semi (10.0f), 0.24f, juce::Justification::centredLeft);
        const double ms = 1000.0 * processor.getLatencySamples() / juce::jmax (1.0, processor.getSampleRate());
        g.setColour (C::faint);
        g.setFont (Obsidian::medium (11.0f));
        g.drawText (ms < 0.05 ? juce::String ("no latency") : "latency " + juce::String (ms, 1) + " ms",
                    phaseSelect.getBounds().toFloat().translated (0.0f, (float) phaseSelect.getHeight() + 4.0f).withHeight (16.0f),
                    juce::Justification::centredLeft, false);
    }

    // Footer: version bottom-left, update notice bottom-right.
    auto footer = getLocalBounds().removeFromBottom (footerHeight).reduced (18, 0).toFloat();
    g.setColour (Theme::faint);
    Obsidian::drawTracked (g, juce::String::fromUTF8 ("RAZ BURG AUDIOCRAFTS  \xc2\xb7  VELUM ") + JucePlugin_VersionString, footer,
                           Obsidian::semi (9.5f), 0.14f, juce::Justification::centredLeft);
    if (! update.isVisible())
    {
        g.setFont (Obsidian::medium (11.0f));
        g.drawText (juce::String::fromUTF8 ("Double-click a knob: reset  \xc2\xb7  Shift-drag: fine  \xc2\xb7  Right-click Learn: copy bands"),
                    footer, juce::Justification::centredRight, false);
    }
}

VelumEngine::LearnMap VelumView::senseMap() const
{
    auto& e = processor.getEngine();
    return e.mapValid.load() ? e.map() : VelumEngine::defaultMap();
}

juce::Rectangle<float> VelumView::senseCell (int i, int count) const
{
    // Between the Range knob and Copy to Dual.
    auto area = juce::Rectangle<float> ((float) senseRange.getRight() + 24.0f, (float) bandPocket.getY() + 32.0f,
                                        (float) toDual.getX() - (float) senseRange.getRight() - 48.0f, (float) bandPocket.getHeight() - 40.0f);
    const float w = area.getWidth() / (float) juce::jmax (4, count);
    return area.withX (area.getX() + w * (float) i).withWidth (w - 8.0f);
}

void VelumView::layoutBandKeys()
{
    if (soloKeys[0] == nullptr)
        return;   // still constructing
    const int m = mode();
    int solos = 0, bypasses = 0;
    auto row = bandPocket.withTrimmedTop (26).withTrimmedBottom (6).reduced (12, 0);
    if (m == 0)
    {
        // Single: Solo under Wide.
        auto slot = row.removeFromRight (200);
        soloKeys[0]->setButtonText ("Solo");
        soloKeys[0]->setBounds (slot.withSizeKeepingCentre (128, 34).translated (0, 22));
        solos = 1;
    }
    else if (m == 1)
    {
        // Dual: a Solo / Bypass column at the right of each group (Sh, then S).
        auto a = row;
        auto left = a.removeFromLeft (a.getWidth() / 2 - 10);
        a.removeFromLeft (20);
        for (int b = 0; b < 2; ++b)
        {
            auto col = (b == 0 ? left : a).removeFromRight (78).withSizeKeepingCentre (74, 76);
            soloKeys[(size_t) b]->setButtonText ("Solo");
            bypassKeys[(size_t) b]->setButtonText ("Bypass");
            soloKeys[(size_t) b]->setBounds (col.removeFromTop (36));
            col.removeFromTop (4);
            bypassKeys[(size_t) b]->setBounds (col.removeFromTop (36));
        }
        solos = bypasses = 2;
    }
    else
    {
        // Sense: S and Off at the bottom of each band's cell.
        const int n = senseMap().numBands;
        shownSenseBands = n;
        for (int b = 0; b < n; ++b)
        {
            auto keys = senseCell (b, n).reduced (4.0f, 4.0f);
            keys = keys.removeFromBottom (30.0f);
            const float half = keys.getWidth() * 0.5f;
            soloKeys[(size_t) b]->setButtonText (half >= 44.0f ? "Solo" : "S");
            bypassKeys[(size_t) b]->setButtonText ("Off");
            soloKeys[(size_t) b]->setBounds (keys.removeFromLeft (half - 1.0f).toNearestInt());
            bypassKeys[(size_t) b]->setBounds (keys.withTrimmedLeft (1.0f).toNearestInt());
        }
        solos = bypasses = n;
    }
    for (int b = 0; b < VelumEngine::maxBands; ++b)
    {
        soloKeys[(size_t) b]->setVisible (b < solos);
        bypassKeys[(size_t) b]->setVisible (b < bypasses);
    }
}

void VelumView::resized()
{
    auto r = getLocalBounds();
    auto bar = r.removeFromTop (toolbarHeight).reduced (16, 0).withSizeKeepingCentre (getWidth() - 32, 30);
    {
        const auto footer = r.removeFromBottom (footerHeight).reduced (18, 0);
        update.setBounds (footer.withLeft (footer.getRight() - update.getIdealWidth()).withSizeKeepingCentre (update.getIdealWidth(), 24));
    }

    bar.removeFromLeft (280);   // room for the brand text (set larger since 0.2.0)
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

    // The unit: y 54..766, ears 58 px each side.
    plateArea = juce::Rectangle<int> (6, toolbarHeight + 4, getWidth() - 12, getHeight() - toolbarHeight - footerHeight - 8);
    const int x0 = plateArea.getX() + earWidth + 22;            // 86
    const int x1 = plateArea.getRight() - earWidth - 22;        // 1194
    const int top = plateArea.getY();

    badgeArea  = { getWidth() / 2 - 200, top + 8, 400, 18 };
    headerArea = { x0, top + 26, 452, 60 };   // ends before the mode selector

    screenPocket = { x0, top + 102, 800, 330 };
    bandPocket   = { x0, screenPocket.getBottom() + 14, 800, 140 };
    sidePocket   = { screenPocket.getRight() + 16, screenPocket.getY(), x1 - screenPocket.getRight() - 16, bandPocket.getBottom() - screenPocket.getY() };
    mainPocket   = { x0, bandPocket.getBottom() + 14, x1 - x0, plateArea.getBottom() - 14 - bandPocket.getBottom() - 14 };

    // Mode selector and Learn above the screen, right of the brand.
    modeSelect.setBounds (screenPocket.getRight() - 336, top + 46, 336, 42);
    learn.setBounds (sidePocket.getX() + 24, top + 46, sidePocket.getWidth() - 48, 42);

    screen.setBounds (screenPocket.reduced (6));

    // Side column: Amount, Listen / Mid-Side, phase.
    {
        auto s = sidePocket.reduced (14, 0);
        amount.setBounds (s.getX(), s.getY() + 6, s.getWidth(), 300);
        auto pills = juce::Rectangle<int> (s.getX() + 6, s.getY() + 318, s.getWidth() - 12, 38);
        listen.setBounds (pills.removeFromLeft (pills.getWidth() / 2 - 5));
        pills.removeFromLeft (10);
        midSide.setBounds (pills);
        phaseSelect.setBounds (s.getX() + 6, sidePocket.getBottom() - 80, s.getWidth() - 12, 38);
    }

    // Band row: contents depend on the mode (only one group is visible at a time).
    {
        auto row = bandPocket.withTrimmedTop (26).withTrimmedBottom (6).reduced (12, 0);
        auto slots = [] (juce::Rectangle<int> area, std::initializer_list<juce::Component*> items)
        {
            const int w = area.getWidth() / (int) items.size();
            for (auto* c : items)
                c->setBounds (area.removeFromLeft (w));
        };
        // Single: three knobs + Wide.
        {
            auto a = row;
            auto pillSlot = a.removeFromRight (200);
            slots (a, { &singleFreq, &singleWidth, &singleRange });
            wide.setBounds (pillSlot.withSizeKeepingCentre (128, 34).translated (0, -20));
        }
        // Dual: Sh group | S group, with a gap between.
        {
            auto a = row;
            auto left = a.removeFromLeft (a.getWidth() / 2 - 10);
            a.removeFromLeft (20);
            left.removeFromRight (78);   // Solo / Bypass column (layoutBandKeys)
            a.removeFromRight (78);
            slots (left, { &shFreq, &shWidth, &shRange });
            slots (a, { &sFreq, &sWidth, &sRange });
        }
        // Sense: Range, learned map, Copy to Dual.
        {
            auto a = row;
            senseRange.setBounds (a.removeFromLeft (130));
            toDual.setBounds (a.removeFromRight (170).withSizeKeepingCentre (150, 38).translated (0, -6));
        }
    }
    layoutBandKeys();

    // Dynamics row.
    {
        auto row = mainPocket.withTrimmedTop (22).reduced (16, 0);
        const int w = row.getWidth() / 6;
        for (auto* k : { &speed, &character, &follow, &lookahead, &mix, &output })
            k->setBounds (row.removeFromLeft (w).withHeight (128));
    }
    repaint();
}

juce::String VelumView::layoutJson() const
{
    auto* root = new juce::DynamicObject();
    auto rect = [] (juce::Rectangle<float> r)
    {
        juce::Array<juce::var> a { r.getX(), r.getY(), r.getWidth(), r.getHeight() };
        return juce::var (a);
    };
    root->setProperty ("size", rect (getLocalBounds().toFloat()));
    root->setProperty ("unit", rect (plateArea.toFloat()));
    root->setProperty ("earWidth", earWidth);
    auto* pockets = new juce::DynamicObject();
    pockets->setProperty ("screen", rect (screenPocket.toFloat()));
    pockets->setProperty ("bands", rect (bandPocket.toFloat()));
    pockets->setProperty ("side", rect (sidePocket.toFloat()));
    pockets->setProperty ("main", rect (mainPocket.toFloat()));
    root->setProperty ("pockets", juce::var (pockets));
    auto* parts = new juce::DynamicObject();
    parts->setProperty ("screen", rect (screen.getBounds().toFloat()));
    parts->setProperty ("modeSelect", rect (modeSelect.getBounds().toFloat()));
    parts->setProperty ("learn", rect (learn.getBounds().toFloat()));
    parts->setProperty ("phaseSelect", rect (phaseSelect.getBounds().toFloat()));
    root->setProperty ("parts", juce::var (parts));
    // Fixed knobs get a recessed well in the faceplate.
    auto* wells = new juce::DynamicObject();
    for (auto [name, k] : std::initializer_list<std::pair<const char*, const Knob*>> {
             { "amount", &amount }, { "speed", &speed }, { "character", &character }, { "follow", &follow },
             { "lookahead", &lookahead }, { "mix", &mix }, { "output", &output } })
        wells->setProperty (name, rect (k->dialBounds() + k->getPosition().toFloat()));
    root->setProperty ("wells", juce::var (wells));
    return juce::JSON::toString (juce::var (root));
}

//==============================================================================
// Settings key for the remembered window size ("Velum2": sizes saved by the first test builds are not reused).
static const char* const sizeKey = "Velum2";

VelumEditor::VelumEditor (VelumProcessor& p)
    : AudioProcessorEditor (p), view (p)
{
    view.setLookAndFeel (&lookAndFeel);
    view.setBounds (0, 0, VelumView::designWidth, VelumView::designHeight);
    addAndMakeVisible (view);

    constexpr double aspect = (double) VelumView::designWidth / (double) VelumView::designHeight;
    setResizable (true, true);
    setResizeLimits (VelumView::designWidth * 5 / 10, VelumView::designHeight * 5 / 10,
                     VelumView::designWidth * 3, VelumView::designHeight * 3);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio (aspect);
    // Opens large (or at the size the user last chose), so knobs and text are easy to read.
    openScale = rba::EditorSize::initialScale (sizeKey, VelumView::designWidth, VelumView::designHeight, 0.5f, 3.0f, p.wrapperType);
    rba::EditorSize::OnScreenCheck::attach (*this, sizeKey);
    setSize (juce::roundToInt (VelumView::designWidth * openScale), juce::roundToInt (VelumView::designHeight * openScale));

    startTimerHz (30);
}

VelumEditor::~VelumEditor()
{
    const float s = (float) getWidth() / (float) VelumView::designWidth;
    if (openScale > 0.0f && std::abs (s - openScale) > 0.01f)
        rba::EditorSize::rememberScale (sizeKey, s);
    view.setLookAndFeel (nullptr);
}

void VelumEditor::resized()
{
    const auto scale = (float) getWidth() / (float) VelumView::designWidth;
    view.setTransform (juce::AffineTransform::scale (scale));
    // Not while constructing: setResizeLimits() resizes to the minimum first, which must not be saved.
    if (openScale > 0.0f && scale > 0.0f && std::abs (scale - openScale) > 0.01f)
        rba::EditorSize::rememberScaleSoon (sizeKey, scale);
}
