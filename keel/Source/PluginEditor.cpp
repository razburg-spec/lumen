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
        s.paintButtonBody = [] (juce::Graphics& g, juce::Rectangle<float> r, bool highlighted, bool down, bool lit, juce::Colour)
        {
            return Obsidian::paintKey (g, r, highlighted, down, lit);
        };
        return s;
    }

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

    juce::String signedDb (float v) { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB"; }
}

//==============================================================================
KeelView::KeelView (KeelProcessor& p)
    : processor (p),
      screen (p),
      roleSelect  (p.apvts, ParamID::role,     { "KICK", "BASS" }),
      pairSelect  (p.apvts, ParamID::pair,     { "A", "B", "C", "D" }),
      ownerSelect (p.apvts, ParamID::subOwner, { "KICK", "SHARED", "BASS" }),
      invertAttachment (p.apvts, ParamID::bassInvert, invert),
      deltaAttachment  (p.apvts, ParamID::delta, delta),
      balance   (p.apvts, ParamID::balance,   "Balance",    Knob::Size::big),
      crossover (p.apvts, ParamID::crossover, "Crossover",  Knob::Size::mini),
      subDepth  (p.apvts, ParamID::subDepth,  "Sub Depth",  Knob::Size::mini),
      monoBelow (p.apvts, ParamID::monoBelow, "Bass Mono",  Knob::Size::mini),
      carve     (p.apvts, ParamID::carve,     "Carve"),
      punch     (p.apvts, ParamID::punch,     "Punch"),
      kickLevel (p.apvts, ParamID::kickLevel, "Kick Level"),
      bassLevel (p.apvts, ParamID::bassLevel, "Bass Level"),
      presets (p.apvts, p.history),
      licence (*p.licence),
      licenceBadge (*p.licence, activationStyle())
{
    Obsidian::setAccent (Theme::accent, Theme::brandCyan, Theme::roseDeep);

    balance.setCaption ("kick against bass, same total level");
    balance.setBipolar (true);
    for (auto* k : { &kickLevel, &bassLevel })
        k->setBipolar (true);
    balance.setValueText ([] (float v)
    {
        const int b = juce::roundToInt (v);
        return b == 0 ? juce::String ("even") : (b < 0 ? "kick " + juce::String (-b) : "bass " + juce::String (b));
    });
    crossover.setValueText ([] (float v) { return juce::String (juce::roundToInt (v)) + " Hz"; });
    subDepth.setValueText ([] (float v) { return v < 0.05f ? juce::String ("0 dB") : "-" + juce::String (v, 1) + " dB"; });
    monoBelow.setValueText ([] (float v) { return v <= 20.5f ? juce::String ("off") : juce::String (juce::roundToInt (v)) + " Hz"; });
    carve.setValueText ([] (float v) { return v < 0.5f ? juce::String ("off") : juce::String (juce::roundToInt (v)) + " %"; });
    punch.setValueText ([] (float v) { return v < 25.0f ? "smooth" : (v > 75.0f ? "tight" : juce::String (juce::roundToInt (v)) + " %"); });
    kickLevel.setValueText ([] (float v) { return signedDb (v); });
    bassLevel.setValueText ([] (float v) { return signedDb (v); });

    for (auto* c : std::initializer_list<juce::Component*> { &screen, &roleSelect, &pairSelect, &ownerSelect, &invert, &delta,
                                                             &balance, &crossover, &subDepth, &monoBelow, &carve, &punch, &kickLevel, &bassLevel })
        addAndMakeVisible (c);
    for (auto* b : { &invert, &delta })
        b->setClickingTogglesState (true);

    // Tooltips
    roleSelect.setTooltip ("What this track is. Put one Keel on the kick and one on the bass");
    pairSelect.setTooltip ("Which kick goes with which bass. Instances with the same letter are linked");
    ownerSelect.setTooltip ("Who holds the lowest octave. The other one steps back below the crossover by Sub Depth.\nSHARED: nobody steps back");
    screen.setTooltip ("Amber: the kick. Blue: the bass. Where they overlap, the screen glows.\n"
                       "Bars under the centre line: the room the bass makes under the kick right now.\n"
                       "The strip below shows the last three seconds");
    balance.slider.setTooltip ("Kick against bass. Moves both at once and keeps the total level the same");
    crossover.slider.setTooltip ("Where the sub ends");
    subDepth.slider.setTooltip ("How far the one that does not own the sub steps back below the crossover");
    monoBelow.slider.setTooltip ("The bass is mono below this frequency (off at the left end)");
    carve.slider.setTooltip ("How much room the bass makes under each kick. Only in the bands where the two really meet, "
                             "and only while the kick sounds");
    punch.slider.setTooltip ("Smooth: the room follows the kick's body. Tight: only its attack, and the kick's attack gets a lift");
    kickLevel.slider.setTooltip ("Kick level (works from either track)");
    bassLevel.slider.setTooltip ("Bass level (works from either track)");
    invert.setTooltip ("Flip the bass polarity. Try it when SUB PHASE reads 'cancels'");
    delta.setTooltip ("Delta: listen only to what Keel takes away on this track");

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
    addAndMakeVisible (licenceBadge);
    licenceBadge.onClick = [this] { showActivation (true); };
    if (RBA_EVALUATION_GAPS && ! licence.isActivated())
        showActivation (true);
}

KeelView::~KeelView()
{
    processor.history.removeChangeListener (this);
}

void KeelView::changeListenerCallback (juce::ChangeBroadcaster*) { updateHistoryButtons(); }

void KeelView::updateHistoryButtons()
{
    undoButton.setEnabled (processor.history.canUndo());
    redoButton.setEnabled (processor.history.canRedo());
}

void KeelView::showManual (bool show)
{
    if (! show) { manual.reset(); return; }
    manual = std::make_unique<ManualPanel>();
    manual->onClose = [this] { juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<KeelView> (this)]
                                                                 { if (safe != nullptr) safe->showManual (false); }); };
    addAndMakeVisible (*manual);
    manual->setBounds (getLocalBounds());
    manual->grabKeyboardFocus();
    if (activation != nullptr)
        activation->toFront (false);
}

void KeelView::showActivation (bool show)
{
    if (! show) { activation.reset(); return; }
    activation = std::make_unique<rba::ActivationPanel> (licence, activationStyle());
    activation->onClose = [this] { juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<KeelView> (this)]
                                                                     { if (safe != nullptr) safe->showActivation (false); }); };
    addAndMakeVisible (*activation);
    activation->setBounds (getLocalBounds());
}

void KeelView::poll()
{
    screen.poll();

    // Link status: who is on the other side.
    auto& e = processor.getEngine();
    const bool isBass = processor.role() == KeelLink::bass;
    const juce::String other = isBass ? "KICK" : "BASS";
    const juce::String dot (juce::CharPointer_UTF8 ("  \xc2\xb7  "));
    const juce::String pairName = Choices::pairs()[processor.pair() - 1];
    juce::String text;
    const int partners = e.numPartners();
    if (partners > 0)
        text = "LINKED" + dot + "PAIR " + pairName + dot + juce::String (partners) + " " + other + (partners > 1 ? "S" : "");
    else
    {
        int waiting = 0;
        e.link().forEachInPair (processor.pair(), isBass ? KeelLink::kick : KeelLink::bass, [&] (const KeelLink::Slot&) { ++waiting; });
        text = waiting > 0 ? "PAIR " + pairName + dot + other + " FOUND" + dot + "PRESS PLAY"
                           : "PAIR " + pairName + dot + "WAITING FOR THE " + other;
    }
    if (text != linkText || linkedNow != (partners > 0))
    {
        linkText = text;
        linkedNow = partners > 0;
    }
    repaint (sidePocket);
}

//==============================================================================
void KeelView::paintFallbackPanel (juce::Graphics& g)
{
    // Vector faceplate (the series' rack frame) until a 3D render of Keel's layout exists.
    const auto unit = plateArea.toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (unit.translated (0.0f, 5.0f), 8.0f);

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

void KeelView::paintReadout (juce::Graphics& g)
{
    // Link LED + status.
    {
        auto r = juce::Rectangle<float> ((float) sidePocket.getX() + 18.0f, (float) sidePocket.getY() + 12.0f, (float) sidePocket.getWidth() - 36.0f, 16.0f);
        const auto led = r.removeFromLeft (10.0f).withSizeKeepingCentre (9.0f, 9.0f);
        if (linkedNow)
        {
            g.setColour (C::accent.withAlpha (0.35f));
            g.fillEllipse (led.expanded (4.0f));
        }
        g.setColour (linkedNow ? C::accent : C::faint);
        g.fillEllipse (led);
        r.removeFromLeft (8.0f);
        g.setColour (linkedNow ? C::text : C::muted);
        Obsidian::drawTracked (g, linkText, r, Obsidian::semi (9.5f), 0.16f, juce::Justification::centredLeft);
    }

    const auto& s = screen.sum();
    auto area = readoutArea.toFloat();
    const float rowH = area.getHeight() / 3.0f;
    auto row = [&] (int i, const juce::String& label, const juce::String& value, juce::Colour valueColour)
    {
        auto r = juce::Rectangle<float> (area.getX(), area.getY() + rowH * (float) i, area.getWidth(), rowH).reduced (0.0f, 3.0f);
        g.setColour (C::well.brighter (0.06f));
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (C::muted);
        Obsidian::drawTracked (g, label, r.reduced (12.0f, 0.0f), Obsidian::semi (9.5f), 0.2f, juce::Justification::centredLeft);
        g.setColour (valueColour);
        g.setFont (Obsidian::mono (14.0f));
        g.drawText (value, r.reduced (12.0f, 0.0f), juce::Justification::centredRight, false);
    };
    if (! s.valid)
    {
        row (0, "SUM PEAK", "--", C::faint);
        row (1, "KICK / BASS", "--", C::faint);
        row (2, "SUB PHASE", "--", C::faint);
        return;
    }
    row (0, "SUM PEAK", juce::String (s.sumPeakDb, 1) + " dBFS", s.sumPeakDb > -0.5f ? C::warning : C::text);
    row (1, "KICK / BASS", signedDb (s.kickRmsDb - s.bassRmsDb), C::text);
    const float c = s.subCorrelation;
    row (2, "SUB PHASE", c > 0.3f ? juce::String ("adds up") : (c < -0.3f ? juce::String ("cancels") : juce::String ("neutral")),
         c < -0.3f ? C::warning : (c > 0.3f ? C::accentSoft : C::text));
}

void KeelView::paint (juce::Graphics& g)
{
    g.fillAll (Theme::bg);

    auto bar = getLocalBounds().removeFromTop (toolbarHeight).toFloat();
    g.setGradientFill (juce::ColourGradient (Theme::surface, 0.0f, 0.0f, Theme::bg, 0.0f, bar.getBottom(), false));
    g.fillRect (bar);
    Obsidian::brandMark (g, juce::Rectangle<float> (16.0f, 11.0f, 28.0f, 28.0f));
    g.setColour (Theme::text);
    Obsidian::drawTracked (g, "KEEL", juce::Rectangle<float> (54.0f, 8.0f, 160.0f, 20.0f), Obsidian::semi (16.0f), 0.28f, juce::Justification::centredLeft);
    g.setColour (Theme::brandCyan.withAlpha (0.85f));
    Obsidian::drawTracked (g, "RAZ BURG AUDIOCRAFTS", juce::Rectangle<float> (55.0f, 28.0f, 200.0f, 12.0f), Obsidian::semi (8.5f), 0.22f, juce::Justification::centredLeft);
    g.setColour (Theme::faint);
    g.setFont (Theme::caps (9.5f));
    g.drawText ("PRESET", juce::Rectangle<int> (presets.getX() - 64, presets.getY(), 60, presets.getHeight()).toFloat(), juce::Justification::centredRight, false);

    if (Obsidian::image ("panel_jpg").isValid())
    {
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (plateArea.toFloat().translated (0.0f, 4.0f).expanded (2.0f), 6.0f);
        Obsidian::drawSharp (g, "panel_jpg", plateArea.toFloat(), 0.55f);
    }
    else
    {
        paintFallbackPanel (g);
    }

    Obsidian::paintSeriesBadge (g, badgeArea.toFloat());
    Obsidian::paintBrandHeader (g, headerArea.toFloat(), "KEEL", "Linked Kick & Bass Balancer");

    {
        const double ms = 1000.0 * processor.getLatencySamples() / juce::jmax (1.0, processor.getSampleRate());
        pocketTitle (g, bandPocket, "SUB", "lookahead " + juce::String (ms, 1) + " ms (same on both tracks)");
    }
    pocketTitle (g, mainPocket, "RELATIONSHIP", "");
    g.setColour (C::muted);
    Obsidian::drawTracked (g, "SUB OWNER", ownerSelect.getBounds().toFloat().translated (0.0f, -20.0f).withHeight (16.0f),
                           Obsidian::semi (10.0f), 0.24f, juce::Justification::centredLeft);
    Obsidian::drawTracked (g, "THIS TRACK", roleSelect.getBounds().toFloat().translated (0.0f, -18.0f).withHeight (14.0f),
                           Obsidian::semi (9.0f), 0.24f, juce::Justification::centredLeft);
    Obsidian::drawTracked (g, "PAIR", pairSelect.getBounds().toFloat().translated (0.0f, -18.0f).withHeight (14.0f),
                           Obsidian::semi (9.0f), 0.24f, juce::Justification::centredLeft);

    paintReadout (g);

    auto footer = getLocalBounds().removeFromBottom (footerHeight).reduced (18, 0).toFloat();
    g.setColour (Theme::faint);
    Obsidian::drawTracked (g, juce::String::fromUTF8 ("RAZ BURG AUDIOCRAFTS  \xc2\xb7  KEEL ") + JucePlugin_VersionString, footer,
                           Obsidian::semi (9.5f), 0.14f, juce::Justification::centredLeft);
    if (! update.isVisible())
    {
        g.setFont (Obsidian::medium (11.0f));
        g.drawText (juce::String::fromUTF8 ("Shared knobs move on both tracks  \xc2\xb7  Double-click a knob: type a value  \xc2\xb7  "
                                            "Cmd/Ctrl-click: reset (Option/Alt-click in Pro Tools)"),
                    footer, juce::Justification::centredRight, false);
    }
}

void KeelView::resized()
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

    plateArea = juce::Rectangle<int> (6, toolbarHeight + 4, getWidth() - 12, getHeight() - toolbarHeight - footerHeight - 8);
    const int x0 = plateArea.getX() + earWidth + 22;
    const int x1 = plateArea.getRight() - earWidth - 22;
    const int top = plateArea.getY();

    badgeArea  = { getWidth() / 2 - 200, top + 8, 400, 18 };
    headerArea = { x0, top + 26, 660, 74 };

    screenPocket = { x0, top + 102, 800, 330 };
    bandPocket   = { x0, screenPocket.getBottom() + 14, 800, 140 };
    sidePocket   = { screenPocket.getRight() + 16, screenPocket.getY(), x1 - screenPocket.getRight() - 16, bandPocket.getBottom() - screenPocket.getY() };
    mainPocket   = { x0, bandPocket.getBottom() + 14, x1 - x0, plateArea.getBottom() - 14 - bandPocket.getBottom() - 14 };

    // Role and pair at the top right, over the side column.
    pairSelect.setBounds (x1 - 200, top + 50, 200, 40);
    roleSelect.setBounds (pairSelect.getX() - 20 - 190, top + 50, 190, 40);

    screen.setBounds (screenPocket.reduced (6));

    // Side column: link status, Balance, the sum read-out.
    {
        auto s = sidePocket.reduced (14, 0);
        balance.setBounds (s.getX(), s.getY() + 34, s.getWidth(), 270);
        readoutArea = { s.getX() + 6, s.getY() + 316, s.getWidth() - 12, sidePocket.getBottom() - (s.getY() + 316) - 14 };
    }

    // Sub row: owner, crossover, depth, mono, polarity.
    {
        auto row = bandPocket.withTrimmedTop (26).withTrimmedBottom (6).reduced (14, 0);
        auto ownerArea = row.removeFromLeft (290);
        ownerSelect.setBounds (ownerArea.withTrimmedTop (40).withHeight (40).withTrimmedRight (12));
        crossover.setBounds (row.removeFromLeft (120));
        subDepth.setBounds (row.removeFromLeft (120));
        monoBelow.setBounds (row.removeFromLeft (120));
        row.removeFromLeft (16);
        invert.setBounds (row.withTrimmedTop (40).withHeight (40).withTrimmedRight (8));
    }

    // Relationship row.
    {
        auto row = mainPocket.withTrimmedTop (22).reduced (16, 0);
        auto pillArea = row.removeFromRight (150);
        delta.setBounds (pillArea.withSizeKeepingCentre (130, 40).withY (row.getY() + 44));
        const int w = row.getWidth() / 4;
        for (auto* k : { &carve, &punch, &kickLevel, &bassLevel })
            k->setBounds (row.removeFromLeft (w).withHeight (128));
    }
    repaint();
}

juce::String KeelView::layoutJson() const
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
    parts->setProperty ("modeSelect", rect (pairSelect.getBounds().toFloat()));
    parts->setProperty ("learn", rect (roleSelect.getBounds().toFloat()));
    parts->setProperty ("phaseSelect", rect (ownerSelect.getBounds().toFloat()));
    root->setProperty ("parts", juce::var (parts));
    auto* wells = new juce::DynamicObject();
    for (auto [name, k] : std::initializer_list<std::pair<const char*, const Knob*>> {
             { "depth", &balance }, { "focus", &carve }, { "speed", &punch }, { "balance", &kickLevel }, { "mix", &bassLevel } })
        wells->setProperty (name, rect (k->dialBounds() + k->getPosition().toFloat()));
    root->setProperty ("wells", juce::var (wells));
    return juce::JSON::toString (juce::var (root));
}

//==============================================================================
KeelEditor::KeelEditor (KeelProcessor& p)
    : AudioProcessorEditor (p), view (p)
{
    view.setLookAndFeel (&lookAndFeel);
    view.setBounds (0, 0, KeelView::designWidth, KeelView::designHeight);
    addAndMakeVisible (view);

    constexpr double aspect = (double) KeelView::designWidth / (double) KeelView::designHeight;
    setResizable (true, true);
    setResizeLimits (KeelView::designWidth * 5 / 10, KeelView::designHeight * 5 / 10,
                     KeelView::designWidth * 3, KeelView::designHeight * 3);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio (aspect);
    // Opening size follows the shared rule for all plug-ins (rba/EditorSize.h); the size the user last
    // set always wins.
    openScale = rba::EditorSize::initialScale (sizeKey, KeelView::designWidth, KeelView::designHeight, 0.5f, 3.0f, p.wrapperType);
    rba::EditorSize::OnScreenCheck::attach (*this, sizeKey);
    setSize (juce::roundToInt (KeelView::designWidth * openScale), juce::roundToInt (KeelView::designHeight * openScale));

    startTimerHz (60);
}

KeelEditor::~KeelEditor()
{
    const float s = (float) getWidth() / (float) KeelView::designWidth;
    if (openScale > 0.0f && std::abs (s - openScale) > 0.01f)
        rba::EditorSize::rememberScale (sizeKey, s);
    view.setLookAndFeel (nullptr);
}

void KeelEditor::resized()
{
    const auto scale = (float) getWidth() / (float) KeelView::designWidth;
    view.setTransform (juce::AffineTransform::scale (scale));
    // Remember a size the user picked, never the sizes the window passes through while it is being built.
    if (scale > 0.0f && openScale > 0.0f && std::abs (scale - openScale) > 0.01f)
        rba::EditorSize::rememberScaleSoon (sizeKey, scale);
}
