#include "PluginEditor.h"
#include <rba/EditorSize.h>

namespace
{
    rba::ActivationStyle activationStyle()
    {
        rba::ActivationStyle s { Theme::bg, Theme::surface, Theme::raised, Theme::line, Theme::text, Theme::muted, Theme::faint,
                                 Theme::rose, Theme::brandTop, Theme::brandBottom, Theme::roseLight, Theme::warning, {} };
        s.drawLogo = [] (juce::Graphics& g, juce::Rectangle<float> area) { drawBrandMark (g, area); };
        return s;
    }
}

MatteView::MatteView (MatteProcessor& p)
    : processor (p),
      phase (p.apvts, ParamID::phase),
      screen (p),
      depth (p.apvts, ParamID::depth, "Depth", true),
      focus (p.apvts, ParamID::focus, "Focus"),
      speed (p.apvts, ParamID::speed, "Speed"),
      balance (p.apvts, ParamID::balance, "Balance"),
      mix (p.apvts, ParamID::mix, "Mix"),
      output (p.apvts, ParamID::output, "Output"),
      autoGainAttachment (p.apvts, ParamID::autoGain, autoGain),
      deltaAttachment (p.apvts, ParamID::delta, delta),
      sidechainAttachment (p.apvts, ParamID::sidechain, sidechain),
      stereoWatch (*p.apvts.getParameter (ParamID::stereo), [this] (float) { updateToggles(); }),
      learnLengthWatch (*p.apvts.getParameter (ParamID::learnLength), [this] (float) { updateLearn(); }),
      protectWatch1 (*p.apvts.getParameter (ParamID::toneProtect), [this] (float) { updateToggles(); }),
      protectWatch2 (*p.apvts.getParameter (ParamID::transientProtect), [this] (float) { updateToggles(); }),
      protectWatch3 (*p.apvts.getParameter (ParamID::brightnessKeep), [this] (float) { updateToggles(); }),
      presets (p.apvts, p.history),
      licence (*p.licence),
      licenceBadge (*p.licence, activationStyle())
{
    output.bipolar = true;
    for (juce::Component* c : { (juce::Component*) &phase, (juce::Component*) &learn, (juce::Component*) &learnLength,
                                (juce::Component*) &screen, (juce::Component*) &depth, (juce::Component*) &focus,
                                (juce::Component*) &speed, (juce::Component*) &balance, (juce::Component*) &mix,
                                (juce::Component*) &output, (juce::Component*) &autoGain, (juce::Component*) &delta,
                                (juce::Component*) &stereo, (juce::Component*) &protect, (juce::Component*) &sidechain,
                                (juce::Component*) &presets, (juce::Component*) &undoButton, (juce::Component*) &redoButton,
                                (juce::Component*) &resetButton, (juce::Component*) &helpButton })
        addAndMakeVisible (c);

    for (auto* b : { &autoGain, &delta, &sidechain })
        b->setClickingTogglesState (true);
    learn.outlined = true;

    learn.setTooltip ("Learn the singer: Matte listens (10 s, 20 s or the whole song), maps the resonances that keep coming back, "
                      "and treats them steadily. Click again to stop early.");
    learnLength.setTooltip ("How long Learn listens");
    delta.setTooltip ("Listen only to what Matte removes");
    stereo.setTooltip ("Stereo: Link (both sides together), Mid-Side, or Split (left and right apart)");
    protect.setTooltip ("Tone Protect, Transient Protect, Brightness Keep");
    sidechain.setTooltip ("Detect on the external sidechain input");
    autoGain.setTooltip ("Make up the level the softening took, so you compare at equal loudness");
    phase.setTooltip ("Live: zero latency. Natural: minimum phase, a few ms. Linear: linear phase (adds latency)");

    learn.onClick = [this]
    {
        if (processor.getEngine().isLearning()) processor.stopLearn();
        else processor.startLearn();
        updateLearn();
    };
    learnLength.onClick = [this] { showLearnMenu(); };
    stereo.onClick = [this]
    {
        auto* param = processor.apvts.getParameter (ParamID::stereo);
        const int next = (juce::roundToInt (rba::currentValue (processor.apvts, ParamID::stereo)) + 1) % 3;
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->convertTo0to1 ((float) next));
        param->endChangeGesture();
    };
    protect.onClick = [this] { showProtectMenu(); };

    processor.onMapChanged = [this] { screen.refreshNodes(); updateLearn(); };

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

    updateToggles();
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

void MatteView::updateToggles()
{
    stereo.caption = Choices::stereo()[juce::roundToInt (rba::currentValue (processor.apvts, ParamID::stereo))];
    stereo.setToggleState (juce::roundToInt (rba::currentValue (processor.apvts, ParamID::stereo)) != 0, juce::dontSendNotification);
    const int on = (rba::currentValue (processor.apvts, ParamID::toneProtect) > 0.5f ? 1 : 0)
                 + (rba::currentValue (processor.apvts, ParamID::transientProtect) > 0.5f ? 1 : 0)
                 + (rba::currentValue (processor.apvts, ParamID::brightnessKeep) > 0.5f ? 1 : 0);
    protect.caption = "Protect " + juce::String (on) + "/3";
    protect.setToggleState (on > 0, juce::dontSendNotification);
    stereo.repaint();
    protect.repaint();
}

void MatteView::updateLearn()
{
    auto& e = processor.getEngine();
    const int len = juce::roundToInt (rba::currentValue (processor.apvts, ParamID::learnLength));
    learnLength.caption = Choices::learnLength()[len];

    const juce::String dot (juce::CharPointer_UTF8 ("  \xc2\xb7  "));
    juce::String status;
    if (e.isLearning())
    {
        learn.caption = "Learning " + juce::String (juce::roundToInt (e.learnedSeconds())) + " s";
        learn.progress = e.learnProgress();
        status = "LEARNING" + dot + "PLAY THE TRACK";
        learn.setToggleState (true, juce::dontSendNotification);
    }
    else
    {
        learn.caption = processor.getNodes().empty() ? "Learn" : "Relearn";
        learn.progress = -1.0f;
        learn.setToggleState (false, juce::dontSendNotification);
        int active = 0;
        for (auto& n : processor.getNodes()) active += n.enabled ? 1 : 0;
        status = active > 0 ? "LEARNED" + dot + juce::String (active) + (active == 1 ? " RESONANCE" : " RESONANCES")
                            : "LISTENING LIVE" + dot + "PRESS LEARN TO MAP THE SINGER";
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

void MatteView::showProtectMenu()
{
    juce::PopupMenu m;
    auto add = [&] (int id, const char* paramId, const char* text)
    { m.addItem (id, text, true, rba::currentValue (processor.apvts, paramId) > 0.5f); };
    add (1, ParamID::toneProtect, "Tone Protect (spare the voice's fundamental)");
    add (2, ParamID::transientProtect, "Transient Protect (ease off on attacks)");
    add (3, ParamID::brightnessKeep, "Brightness Keep (keep the air)");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&protect),
                     [safe = juce::Component::SafePointer<MatteView> (this)] (int r)
                     {
                         if (safe == nullptr || r == 0) return;
                         const char* ids[] = { ParamID::toneProtect, ParamID::transientProtect, ParamID::brightnessKeep };
                         auto* param = safe->processor.apvts.getParameter (ids[r - 1]);
                         param->beginChangeGesture();
                         param->setValueNotifyingHost (param->getValue() > 0.5f ? 0.0f : 1.0f);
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
void MatteView::resized()
{
    leftEar = { 6.0f, 10.0f, 52.0f, (float) designHeight - 20.0f };
    rightEar = { (float) designWidth - 58.0f, 10.0f, 52.0f, (float) designHeight - 20.0f };
    body = { 66.0f, 8.0f, (float) designWidth - 132.0f, (float) designHeight - 16.0f };

    logoArea = { 100.0f, 36.0f, 64.0f, 64.0f };
    phase.setBounds (770, 40, 340, 62);
    learnLength.setBounds (1124, 46, 104, 50);
    learn.setBounds (1240, 38, 230, 66);

    presets.setBounds (100, 126, 430, 40);
    undoButton.setBounds (544, 129, 38, 34);
    redoButton.setBounds (586, 129, 38, 34);
    resetButton.setBounds (632, 129, 72, 34);
    helpButton.setBounds (712, 129, 38, 34);
    licenceBadge.setBounds (1346, 128, 124, 36);

    screen.setBounds (100, 180, 1036, 520);
    depth.setBounds (1170, 196, 300, 420);

    const int knobW = 158, knobY = 730, knobH = 170;
    int x = 100;
    for (auto* k : { &focus, &speed, &balance, &mix, &output })
    {
        k->setBounds (x, knobY, knobW, knobH);
        x += 172;
    }
    autoGain.setBounds (x + 10, knobY + 40, 150, 52);

    delta.setBounds (1176, 742, 140, 56);
    stereo.setBounds (1330, 742, 140, 56);
    protect.setBounds (1176, 812, 140, 56);
    sidechain.setBounds (1330, 812, 140, 56);

    if (update.isVisible())
        update.setBounds (juce::Rectangle<int> (1470 - update.getIdealWidth(), 912, update.getIdealWidth(), 26));

    if (manual != nullptr) manual->setBounds (getLocalBounds());
    if (activation != nullptr) activation->setBounds (getLocalBounds());
}

void MatteView::paint (juce::Graphics& g)
{
    g.fillAll (Theme::bg);
    drawRackSide (g, leftEar, true);
    drawRackSide (g, rightEar, false);
    drawObsidianPanel (g, body);

    // Brand: logo mark, product name with its descriptor, and the company line
    drawBrandMark (g, logoArea);
    g.setColour (Theme::text);
    g.setFont (Theme::font (50.0f).withExtraKerningFactor (0.26f));
    const juce::String name ("MATTE");
    const float nameW = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), name);
    g.drawText (name, juce::Rectangle<float> (182.0f, 30.0f, nameW + 20.0f, 52.0f), juce::Justification::centredLeft);
    g.setColour (Theme::rose);
    g.setFont (Theme::caps (14.0f, 0.24f));
    g.drawText ("SMART RESONANCE SOFTENER", juce::Rectangle<float> (182.0f + nameW + 22.0f, 52.0f, 300.0f, 22.0f), juce::Justification::centredLeft);
    g.setColour (Theme::muted);
    g.setFont (Theme::caps (13.0f, 0.32f));
    g.drawText ("RAZ BURG AUDIOCRAFTS", juce::Rectangle<float> (184.0f, 82.0f, 360.0f, 20.0f), juce::Justification::centredLeft);

    // Depth caption ring area is drawn by the knob; footer
    g.setColour (Theme::faint.brighter (0.2f));
    g.setFont (Theme::mono (14.0f));
    g.drawText ("v" + juce::String (JucePlugin_VersionString), juce::Rectangle<float> (100.0f, 912.0f, 200.0f, 26.0f), juce::Justification::centredLeft);
    g.setColour (Theme::rose.withAlpha (0.85f));
    g.setFont (Theme::caps (12.5f, 0.3f));
    g.drawText ("SURGICAL PARTNER PACK", juce::Rectangle<float> (580.0f, 912.0f, 400.0f, 26.0f), juce::Justification::centred);
}

//==============================================================================
MatteEditor::MatteEditor (MatteProcessor& p)
    : AudioProcessorEditor (p), view (p), proc (p)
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
    // Opens large (or at the size the user last chose), so knobs and text are easy to read.
    openScale = rba::EditorSize::initialScale ("Matte", MatteView::designWidth, MatteView::designHeight, 0.5f, 3.0f, p.wrapperType);
    rba::EditorSize::OnScreenCheck::attach (*this, "Matte");
    setSize (juce::roundToInt (MatteView::designWidth * openScale), juce::roundToInt (MatteView::designHeight * openScale));

    startTimerHz (60);
}

MatteEditor::~MatteEditor()
{
    const float s = (float) getWidth() / (float) MatteView::designWidth;
    if (std::abs (s - openScale) > 0.01f)
        rba::EditorSize::rememberScale ("Matte", s);
    view.setLookAndFeel (nullptr);
}

void MatteEditor::resized()
{
    const auto scale = (float) getWidth() / (float) MatteView::designWidth;
    view.setTransform (juce::AffineTransform::scale (scale));
    if (scale > 0.0f && std::abs (scale - openScale) > 0.01f)
        rba::EditorSize::rememberScaleSoon ("Matte", scale);
}
