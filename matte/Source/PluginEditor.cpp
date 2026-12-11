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
                                 Theme::accent, Theme::brandTop, Theme::brandBottom, Theme::brandCyan, Theme::warning, {} };
        s.drawLogo = [] (juce::Graphics& g, juce::Rectangle<float> area) { Obsidian::brandMark (g, area); };
        // The series' rectangular 3D keys, also for Activate and the activation screen.
        s.paintButtonBody = [] (juce::Graphics& g, juce::Rectangle<float> r, bool highlighted, bool down, bool lit, juce::Colour)
        {
            return Obsidian::paintKey (g, r, highlighted, down, lit);
        };
        return s;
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

    juce::String hzText (float hz)
    {
        return hz >= 1000.0f ? juce::String (hz / 1000.0f, hz >= 10000.0f ? 1 : 2) + " kHz" : juce::String (juce::roundToInt (hz)) + " Hz";
    }
}

//==============================================================================
MatteView::MatteView (MatteProcessor& p)
    : processor (p),
      screen (p),
      phaseSelect  (p.apvts, ParamID::phase,  { "LIVE", "NATURAL", "LINEAR" }),
      stereoSelect (p.apvts, ParamID::stereo, { "LINK", "MID-SIDE", "SPLIT" }),
      toneAttachment      (p.apvts, ParamID::toneProtect, tone),
      transientAttachment (p.apvts, ParamID::transientProtect, transient),
      airAttachment       (p.apvts, ParamID::brightnessKeep, air),
      sidechainAttachment (p.apvts, ParamID::sidechain, sidechain),
      deltaAttachment     (p.apvts, ParamID::delta, delta),
      autoGainAttachment  (p.apvts, ParamID::autoGain, autoGain),
      learnLengthWatch (*p.apvts.getParameter (ParamID::learnLength), [this] (float) { updateLearn(); }),
      depth     (p.apvts, ParamID::depth,     "Depth",   Knob::Size::big),
      rangeLow  (p.apvts, ParamID::rangeLow,  "Low",     Knob::Size::mini),
      rangeHigh (p.apvts, ParamID::rangeHigh, "High",    Knob::Size::mini),
      focus     (p.apvts, ParamID::focus,     "Focus"),
      speed     (p.apvts, ParamID::speed,     "Speed"),
      balance   (p.apvts, ParamID::balance,   "Balance"),
      mix       (p.apvts, ParamID::mix,       "Mix"),
      output    (p.apvts, ParamID::output,    "Output"),
      presets (p.apvts, p.history),
      licence (*p.licence),
      licenceBadge (*p.licence, activationStyle())
{
    // Same instrument as Velum, with Matte's turquoise glow instead of rose.
    Obsidian::setAccent (Theme::accent, Theme::brandCyan, Theme::roseDeep);
    depth.setCaption ("how deep resonances are softened");
    focus.setValueText ([] (float v) { return v < 25.0f ? "surgical" : (v > 75.0f ? "broad" : juce::String (juce::roundToInt (v)) + " %"); });
    speed.setValueText ([] (float v) { return v < 25.0f ? "fast" : (v > 75.0f ? "smooth" : juce::String (juce::roundToInt (v)) + " %"); });
    balance.setValueText ([] (float v)
    {
        const int b = juce::roundToInt (v);
        return b <= 0 ? juce::String ("moving") : (b >= 100 ? juce::String ("learned") : juce::String (100 - b) + " / " + juce::String (b));
    });
    rangeLow.setValueText ([] (float v) { return hzText (v); });
    rangeHigh.setValueText ([] (float v) { return hzText (v); });

    for (auto* c : std::initializer_list<juce::Component*> { &screen, &phaseSelect, &stereoSelect, &learn, &learnLength,
                                                             &tone, &transient, &air, &sidechain, &delta, &autoGain,
                                                             &depth, &rangeLow, &rangeHigh, &focus, &speed, &balance, &mix, &output })
        addAndMakeVisible (c);

    for (auto* b : { &tone, &transient, &air, &sidechain, &delta, &autoGain })
        b->setClickingTogglesState (true);

    // Tooltips
    learn.setTooltip ("Learn: Matte listens to the track (10 s, 20 s or the whole song), maps the resonances that keep "
                      "coming back, and softens them steadily. Click again to stop early");
    learnLength.setTooltip ("How long Learn listens");
    phaseSelect.setTooltip ("LIVE: no latency, for tracking.\nNATURAL: minimum phase, a few ms, the most musical.\n"
                            "LINEAR: linear phase, the most transparent (more latency)");
    stereoSelect.setTooltip ("LINK: both sides together.\nMID-SIDE: the centre and the sides apart.\nSPLIT: left and right apart");
    depth.slider.setTooltip ("How deep Matte may cut, and how hard it works. 0 dB = nothing happens");
    screen.setTooltip ("Grey: input spectrum. Rose line: output. The glowing curve at the top is what Matte takes away right now.\n"
                       "Resonances are nodes: drag to move (frequency and depth), wheel for width, Alt-click to bypass, right-click for more.\n"
                       "Double-click an empty spot to add a resonance by hand. Drag the edges to set the range");
    rangeLow.slider.setTooltip ("Lower edge of the range Matte works in");
    rangeHigh.slider.setTooltip ("Upper edge of the range Matte works in");
    tone.setTooltip ("Tone Protect: spare the voice's fundamental and its first harmonics");
    transient.setTooltip ("Transient Protect: ease off on attacks so consonants and hits stay sharp");
    air.setTooltip ("Air (Brightness Keep): give back part of the overall top end, so the track stays open");
    sidechain.setTooltip ("Detect on the external sidechain input");
    delta.setTooltip ("Delta: listen only to what Matte removes");
    autoGain.setTooltip ("Make up the level the softening took, so you compare at equal loudness");
    focus.slider.setTooltip ("Surgical: narrow, precise cuts. Broad: wider, gentler areas");
    speed.slider.setTooltip ("How fast Matte follows. Fast: catches every moment. Smooth: rounder, more natural");
    balance.slider.setTooltip ("Moving: only what sticks out right now. Learned: only the mapped resonances. In between: both");
    mix.slider.setTooltip ("Blend with the untreated signal");
    output.slider.setTooltip ("Output level");

    learn.setClickingTogglesState (false);
    learn.onClick = [this]
    {
        if (processor.getEngine().isLearning()) processor.stopLearn();
        else processor.startLearn();
        updateLearn();
    };
    learnLength.setClickingTogglesState (false);
    learnLength.onClick = [this] { showLearnMenu(); };

    processor.onMapChanged = [this] { screen.refreshNodes(); updateLearn(); };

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

    addChildComponent (update);
    update.onVisibilityChanged = [this] { resized(); repaint(); };
    // Test builds (evaluation off) cannot be activated on the site yet: no Activate badge, no panel.
    addChildComponent (licenceBadge);
    licenceBadge.setVisible (RBA_EVALUATION_GAPS);
    licenceBadge.onClick = [this] { showActivation (true); };
    if (RBA_EVALUATION_GAPS && ! licence.isActivated())
        showActivation (true);

    updateLearn();
}

MatteView::~MatteView()
{
    processor.onMapChanged = nullptr;
    processor.history.removeChangeListener (this);
}

void MatteView::changeListenerCallback (juce::ChangeBroadcaster*) { updateHistoryButtons(); }

void MatteView::updateHistoryButtons()
{
    undoButton.setEnabled (processor.history.canUndo());
    redoButton.setEnabled (processor.history.canRedo());
}

void MatteView::updateLearn()
{
    auto& e = processor.getEngine();
    const int len = juce::roundToInt (rba::currentValue (processor.apvts, ParamID::learnLength));
    learnLength.setButtonText (len == 2 ? juce::String ("Song") : Choices::learnLength()[len]);

    const juce::String dot (juce::CharPointer_UTF8 ("  \xc2\xb7  "));
    juce::String status;
    const bool learning = e.isLearning();
    learn.alwaysLit = learning;
    learn.progress = learning ? e.learnProgress() : -1.0f;
    if (learning)
    {
        learn.setButtonText ("Learning " + juce::String (juce::roundToInt (e.learnedSeconds())) + " s");
        status = "LEARNING" + dot + "PLAY THE TRACK";
    }
    else
    {
        learn.setButtonText (processor.getNodes().empty() ? "Learn" : "Re-learn");
        int active = 0;
        for (auto& n : processor.getNodes()) active += n.enabled ? 1 : 0;
        status = active > 0 ? "LEARNED" + dot + juce::String (active) + (active == 1 ? " RESONANCE" : " RESONANCES")
                            : "LISTENING LIVE" + dot + "PRESS LEARN TO MAP THE TRACK";
    }
    screen.status = status;
    learn.repaint();
    learnLength.repaint();
}

void MatteView::showLearnMenu()
{
    juce::PopupMenu m;
    const int current = juce::roundToInt (rba::currentValue (processor.apvts, ParamID::learnLength));
    for (int i = 0; i < Choices::learnLength().size(); ++i)
        m.addItem (i + 1, "Learn for " + Choices::learnLength()[i], true, i == current);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&learnLength),
                     [safe = juce::Component::SafePointer<MatteView> (this)] (int r)
                     {
                         if (safe == nullptr || r == 0) return;
                         auto* param = safe->processor.apvts.getParameter (ParamID::learnLength);
                         param->beginChangeGesture();
                         param->setValueNotifyingHost (param->convertTo0to1 ((float) (r - 1)));
                         param->endChangeGesture();
                     });
}

void MatteView::showManual (bool show)
{
    if (! show) { manual.reset(); return; }
    manual = std::make_unique<ManualPanel>();
    manual->onClose = [this] { juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MatteView> (this)]
                                                                 { if (safe != nullptr) safe->showManual (false); }); };
    addAndMakeVisible (*manual);
    manual->setBounds (getLocalBounds());
    manual->grabKeyboardFocus();
    if (activation != nullptr)
        activation->toFront (false);
}

void MatteView::showActivation (bool show)
{
    if (! show) { activation.reset(); return; }
    activation = std::make_unique<rba::ActivationPanel> (licence, activationStyle());
    activation->onClose = [this] { juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MatteView> (this)]
                                                                     { if (safe != nullptr) safe->showActivation (false); }); };
    addAndMakeVisible (*activation);
    activation->setBounds (getLocalBounds());
}

void MatteView::poll()
{
    screen.poll();
    const bool learning = processor.getEngine().isLearning();
    if (learning || learning != wasLearning)
        updateLearn();
    wasLearning = learning;
}

//==============================================================================
void MatteView::paintFallbackPanel (juce::Graphics& g)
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

void MatteView::paint (juce::Graphics& g)
{
    g.fillAll (Theme::bg);

    // Toolbar strip.
    auto bar = getLocalBounds().removeFromTop (toolbarHeight).toFloat();
    g.setGradientFill (juce::ColourGradient (Theme::surface, 0.0f, 0.0f, Theme::bg, 0.0f, bar.getBottom(), false));
    g.fillRect (bar);
    Obsidian::brandMark (g, juce::Rectangle<float> (16.0f, 11.0f, 28.0f, 28.0f));
    g.setColour (Theme::text);
    Obsidian::drawTracked (g, "MATTE", juce::Rectangle<float> (54.0f, 8.0f, 160.0f, 20.0f), Obsidian::semi (16.0f), 0.28f, juce::Justification::centredLeft);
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
    Obsidian::paintBrandHeader (g, headerArea.toFloat(), "MATTE", "Smart Resonance Softener");

    // Pocket titles.
    {
        const double ms = 1000.0 * processor.getLatencySamples() / juce::jmax (1.0, processor.getSampleRate());
        pocketTitle (g, bandPocket, "DETECTION", ms < 0.05 ? juce::String ("no latency") : "latency " + juce::String (ms, 1) + " ms");
    }
    pocketTitle (g, mainPocket, "SHAPE", "");
    {
        g.setColour (C::muted);
        Obsidian::drawTracked (g, "STEREO", stereoSelect.getBounds().toFloat().translated (0.0f, -22.0f).withHeight (16.0f),
                               Obsidian::semi (10.0f), 0.24f, juce::Justification::centredLeft);
        Obsidian::drawTracked (g, "PROTECT", tone.getBounds().toFloat().translated (0.0f, -22.0f).withHeight (16.0f),
                               Obsidian::semi (10.0f), 0.24f, juce::Justification::centredLeft);
    }

    // Footer: version bottom-left, hints (or the update notice) bottom-right.
    auto footer = getLocalBounds().removeFromBottom (footerHeight).reduced (18, 0).toFloat();
    g.setColour (Theme::faint);
    Obsidian::drawTracked (g, juce::String::fromUTF8 ("RAZ BURG AUDIOCRAFTS  \xc2\xb7  MATTE ") + JucePlugin_VersionString, footer,
                           Obsidian::semi (9.5f), 0.14f, juce::Justification::centredLeft);
    if (! update.isVisible())
    {
        g.setFont (Obsidian::medium (11.0f));
        g.drawText (juce::String::fromUTF8 ("Double-click the graph: add a resonance  \xc2\xb7  Right-click a node: options  \xc2\xb7  Double-click a knob: reset"),
                    footer, juce::Justification::centredRight, false);
    }
}

void MatteView::resized()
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

    // The unit, same frame as Velum: ears 58 px each side.
    plateArea = juce::Rectangle<int> (6, toolbarHeight + 4, getWidth() - 12, getHeight() - toolbarHeight - footerHeight - 8);
    const int x0 = plateArea.getX() + earWidth + 22;
    const int x1 = plateArea.getRight() - earWidth - 22;
    const int top = plateArea.getY();

    badgeArea  = { getWidth() / 2 - 200, top + 8, 400, 18 };
    headerArea = { x0, top + 26, 486, 74 };   // ends before the phase selector

    screenPocket = { x0, top + 102, 800, 330 };
    bandPocket   = { x0, screenPocket.getBottom() + 14, 800, 140 };
    sidePocket   = { screenPocket.getRight() + 16, screenPocket.getY(), x1 - screenPocket.getRight() - 16, bandPocket.getBottom() - screenPocket.getY() };
    mainPocket   = { x0, bandPocket.getBottom() + 14, x1 - x0, plateArea.getBottom() - 14 - bandPocket.getBottom() - 14 };

    // Phase selector above the screen; Learn and its length above the side column.
    phaseSelect.setBounds (screenPocket.getRight() - 300, top + 46, 300, 42);
    {
        auto l = juce::Rectangle<int> (sidePocket.getX() + 24, top + 46, sidePocket.getWidth() - 48, 42);
        learnLength.setBounds (l.removeFromRight (84));
        l.removeFromRight (8);
        learn.setBounds (l);
    }

    screen.setBounds (screenPocket.reduced (6));

    // Side column: Depth, Delta / Auto Gain, stereo.
    {
        auto s = sidePocket.reduced (14, 0);
        depth.setBounds (s.getX(), s.getY() + 6, s.getWidth(), 300);
        auto pills = juce::Rectangle<int> (s.getX() + 6, s.getY() + 318, s.getWidth() - 12, 38);
        delta.setBounds (pills.removeFromLeft (pills.getWidth() / 2 - 5));
        pills.removeFromLeft (10);
        autoGain.setBounds (pills);
        stereoSelect.setBounds (s.getX() + 6, sidePocket.getBottom() - 62, s.getWidth() - 12, 38);
    }

    // Detection row: range knobs, then the protections and the sidechain switch.
    {
        auto row = bandPocket.withTrimmedTop (26).withTrimmedBottom (6).reduced (12, 0);
        rangeLow.setBounds (row.removeFromLeft (130));
        rangeHigh.setBounds (row.removeFromLeft (130));
        row.removeFromLeft (20);
        auto pills = row.withTrimmedTop (36).withHeight (38).withTrimmedRight (8);
        const int gap = 10, w = (pills.getWidth() - 3 * gap) / 4;
        for (auto* b : { &tone, &transient, &air, &sidechain })
        {
            b->setBounds (pills.removeFromLeft (w));
            pills.removeFromLeft (gap);
        }
    }

    // Shape row.
    {
        auto row = mainPocket.withTrimmedTop (22).reduced (16, 0);
        const int w = row.getWidth() / 5;
        for (auto* k : { &focus, &speed, &balance, &mix, &output })
            k->setBounds (row.removeFromLeft (w).withHeight (128));
    }
    repaint();
}

juce::String MatteView::layoutJson() const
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
    parts->setProperty ("modeSelect", rect (phaseSelect.getBounds().toFloat()));
    parts->setProperty ("learn", rect (learn.getBounds().getUnion (learnLength.getBounds()).toFloat()));
    parts->setProperty ("phaseSelect", rect (stereoSelect.getBounds().toFloat()));
    root->setProperty ("parts", juce::var (parts));
    // Fixed knobs get a recessed well in the faceplate.
    auto* wells = new juce::DynamicObject();
    for (auto [name, k] : std::initializer_list<std::pair<const char*, const Knob*>> {
             { "depth", &depth }, { "focus", &focus }, { "speed", &speed }, { "balance", &balance },
             { "mix", &mix }, { "output", &output } })
        wells->setProperty (name, rect (k->dialBounds() + k->getPosition().toFloat()));
    root->setProperty ("wells", juce::var (wells));
    return juce::JSON::toString (juce::var (root));
}

//==============================================================================
MatteEditor::MatteEditor (MatteProcessor& p)
    : AudioProcessorEditor (p), view (p)
{
    view.setLookAndFeel (&lookAndFeel);
    view.setBounds (0, 0, MatteView::designWidth, MatteView::designHeight);
    addAndMakeVisible (view);

    constexpr double aspect = (double) MatteView::designWidth / (double) MatteView::designHeight;
    setResizable (true, true);
    setResizeLimits (MatteView::designWidth * 5 / 10, MatteView::designHeight * 5 / 10,
                     MatteView::designWidth * 3, MatteView::designHeight * 3);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio (aspect);
    // Opening size follows the shared rule for all plug-ins (rba/EditorSize.h); the size the user last
    // set always wins. Key "Matte3": builds up to 0.1.0 saved the half-size minimum by mistake, so that value is dropped.
    openScale = rba::EditorSize::initialScale ("Matte3", MatteView::designWidth, MatteView::designHeight, 0.5f, 3.0f, p.wrapperType);
    rba::EditorSize::OnScreenCheck::attach (*this, "Matte3");
    setSize (juce::roundToInt (MatteView::designWidth * openScale), juce::roundToInt (MatteView::designHeight * openScale));

    startTimerHz (60);
}

MatteEditor::~MatteEditor()
{
    const float s = (float) getWidth() / (float) MatteView::designWidth;
    if (openScale > 0.0f && std::abs (s - openScale) > 0.01f)
        rba::EditorSize::rememberScale ("Matte3", s);
    view.setLookAndFeel (nullptr);
}

void MatteEditor::resized()
{
    const auto scale = (float) getWidth() / (float) MatteView::designWidth;
    view.setTransform (juce::AffineTransform::scale (scale));
    // Not while constructing: setResizeLimits() first resizes to the minimum, which must not be saved
    // (it used to be, so Matte always reopened at half size).
    if (openScale > 0.0f && scale > 0.0f && std::abs (scale - openScale) > 0.01f)
        rba::EditorSize::rememberScaleSoon ("Matte3", scale);
}
