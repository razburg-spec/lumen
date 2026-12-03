#include "UnitPrelude.h"
// The rack's own chrome uses the pack's shared look (taken from Gravity's sources).
namespace gravity
{
    namespace BinaryData = ::GravityBin;
    #include "../../gravity/Source/gui/RackWidgets.h"
}
#include "RackEditor.h"

namespace
{
    namespace Theme = gravity::Theme;
    namespace Rack = gravity::Rack;

    struct UnitInfo { const char* name; const char* kind; };
    rba::ActivationStyle activationStyle()
    {
        rba::ActivationStyle st { Theme::bg, Theme::surface, Theme::raised, Theme::line, Theme::text, Theme::muted, Theme::faint,
                                  Theme::amber, Theme::brandTop, Theme::brandBottom, Theme::brandCyan, Theme::ledRed, {} };
        st.drawLogo = [] (juce::Graphics& g, juce::Rectangle<float> area) { gravity::drawBrandMark (g, area); };
        return st;
    }

    UnitInfo infoFor (const juce::String& key)
    {
        if (key == "gravity") return { "GRAVITY", "BUS COMPRESSOR" };
        if (key == "vertex")  return { "VERTEX", "TRUE-PEAK LIMITER" };
        if (key == "razor")   return { "SHEAR", "CLIPPER" };   // key stays "razor": parameter IDs and saved racks
        return { "UNIT", "" };
    }

    // Signal-flow chevron in the left ear, between two slots.
    void paintFlowArrow (juce::Graphics& g, float cx, float top, float bottom)
    {
        const float cy = (top + bottom) * 0.5f;
        juce::Path p;
        p.addTriangle (cx - 6.0f, cy - 3.0f, cx + 6.0f, cy - 3.0f, cx, cy + 4.0f);
        g.setColour (Theme::amber.withAlpha (0.85f));
        g.fillPath (p);
    }
}

//==============================================================================
void RackKey::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (1.5f);
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillRoundedRectangle (r.translated (0.0f, 1.0f), 4.0f);
    juce::ColourGradient grad (juce::Colour (0xff3a3d42).brighter (highlighted ? 0.12f : 0.0f), r.getX(), r.getY(),
                               juce::Colour (0xff1d1f22), r.getX(), r.getBottom(), false);
    if (down) grad = juce::ColourGradient (juce::Colour (0xff1b1c1f), r.getX(), r.getY(), juce::Colour (0xff2a2c30), r.getX(), r.getBottom(), false);
    g.setGradientFill (grad);
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (juce::Colour (0xff5a5e64).withAlpha (0.8f));
    g.drawRoundedRectangle (r, 4.0f, 1.0f);

    const auto c = r.getCentre();
    const auto ink = highlighted ? Theme::text : Theme::legend.withAlpha (0.9f);
    switch (glyph)
    {
        case Glyph::up:
        case Glyph::down:
        {
            const float s = juce::jmin (r.getWidth(), r.getHeight()) * 0.2f;
            juce::Path p;
            if (glyph == Glyph::up) p.addTriangle (c.x - s, c.y + s * 0.6f, c.x + s, c.y + s * 0.6f, c.x, c.y - s * 0.7f);
            else                    p.addTriangle (c.x - s, c.y - s * 0.6f, c.x + s, c.y - s * 0.6f, c.x, c.y + s * 0.7f);
            g.setColour (isEnabled() ? ink : ink.withAlpha (0.3f));
            g.fillPath (p);
            break;
        }
        case Glyph::power:
        {
            // Lamp: amber when the unit is in the chain, dark when bypassed.
            const bool small = r.getHeight() < 30.0f;
            const auto lamp = juce::Rectangle<float> (9.0f, 9.0f).withCentre ({ c.x, small ? c.y : r.getY() + r.getHeight() * 0.36f });
            if (lit)
            {
                g.setColour (Theme::amber.withAlpha (0.35f));
                g.fillEllipse (lamp.expanded (4.0f));
            }
            g.setColour (lit ? Theme::amber : Theme::amberDim);
            g.fillEllipse (lamp);
            if (small)
                break;
            g.setColour (ink);
            g.setFont (Theme::caps (7.5f, 0.15f));
            g.drawText (lit ? "ON" : "BYPASS", r.withTrimmedTop (r.getHeight() * 0.58f), juce::Justification::centredTop, false);
            break;
        }
        case Glyph::text:
            g.setColour (ink);
            g.setFont (Theme::caps (9.5f, 0.2f));
            g.drawText (getButtonText().toUpperCase(), r, juce::Justification::centred, false);
            break;
    }
}

//==============================================================================
RackSlot::RackSlot (RackProcessor& p, int unitIndex, int pos, bool isExpanded)
    : processor (p), unit (unitIndex), position (pos), expanded (isExpanded)
{
    auto& u = processor.getUnit (unit);
    panel = expanded ? u.createFull() : u.createCompact();
    addAndMakeVisible (*panel);
    if (! expanded)
    {
        panel->onBackgroundClick = [this] { processor.expandedUnit = unit; processor.layoutChanged.sendChangeMessage(); };
        panel->setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    openKey.setButtonText (expanded ? "Collapse" : "Open");
    openKey.setTooltip (expanded ? "Fold this unit back into its strip" : "Open the full interface (the open unit folds back)");
    upKey.setTooltip ("Move earlier in the chain");
    downKey.setTooltip ("Move later in the chain");
    powerKey.setTooltip ("Bypass this unit (its latency is kept, so nothing shifts)");
    openKey.onClick = [this]
    {
        processor.expandedUnit = expanded ? -1 : unit;
        processor.layoutChanged.sendChangeMessage();
    };
    upKey.onClick = [this] { processor.moveUnit (unit, -1); };
    downKey.onClick = [this] { processor.moveUnit (unit, 1); };
    powerKey.onClick = [this] { processor.setBypassed (unit, ! processor.isBypassed (unit)); refresh(); };
    for (auto* k : { &openKey, &upKey, &downKey, &powerKey })
        addAndMakeVisible (k);

    upKey.setEnabled (position > 0);
    downKey.setEnabled (position < processor.getNumUnits() - 1);
    setSize (RackView::designWidth, getDesignHeight());
    refresh();
}

void RackSlot::refresh()
{
    const bool on = ! processor.isBypassed (unit);
    if (powerKey.lit != on)
    {
        powerKey.lit = on;
        powerKey.repaint();
    }
    panel->setAlpha (on ? 1.0f : 0.5f);
}

void RackSlot::paint (juce::Graphics& g)
{
    if (! expanded)
        return;
    // Header bar above the open unit.
    auto bar = juce::Rectangle<float> (10.0f, 2.0f, (float) getWidth() - 20.0f, (float) headerHeight - 4.0f);
    juce::ColourGradient grad (juce::Colour (0xff2b2e32), bar.getX(), bar.getY(), juce::Colour (0xff1c1e21), bar.getX(), bar.getBottom(), false);
    g.setGradientFill (grad);
    g.fillRoundedRectangle (bar, 4.0f);
    g.setColour (Theme::line);
    g.drawRoundedRectangle (bar, 4.0f, 1.0f);

    const auto info = infoFor (processor.getUnit (unit).getKey());
    auto t = bar.reduced (14.0f, 0.0f);
    g.setColour (Theme::amber);
    g.setFont (Rack::seriesFont (11.0f));
    g.drawText (juce::String (position + 1), t.removeFromLeft (20.0f), juce::Justification::centredLeft, false);
    g.setColour (Theme::legend);
    g.setFont (Rack::seriesFont (12.0f));
    const float nameW = g.getCurrentFont().getStringWidthFloat (info.name) + 16.0f;
    g.drawText (info.name, t.removeFromLeft (nameW), juce::Justification::centredLeft, false);
    g.setColour (Theme::scale);
    g.setFont (Theme::caps (8.5f, 0.2f));
    g.drawText (info.kind, t, juce::Justification::centredLeft, false);
}

void RackSlot::resized()
{
    if (expanded)
    {
        panel->setBounds (0, headerHeight, RackView::designWidth, fullHeight);
        auto bar = juce::Rectangle<int> (10, 2, getWidth() - 20, headerHeight - 4).reduced (6, 2);
        openKey.setBounds (bar.removeFromRight (86));
        bar.removeFromRight (6);
        powerKey.setBounds (bar.removeFromRight (40));
        bar.removeFromRight (6);
        downKey.setBounds (bar.removeFromRight (32));
        bar.removeFromRight (4);
        upKey.setBounds (bar.removeFromRight (32));
        return;
    }

    panel->setBounds (0, 0, RackView::designWidth, stripHeight);
    auto c = panel->controlsArea().reduced (6, 4);
    auto top = c.removeFromTop (c.getHeight() / 2 + 4);
    const int w = (top.getWidth() - 8) / 3;
    upKey.setBounds (top.removeFromLeft (w));
    top.removeFromLeft (4);
    downKey.setBounds (top.removeFromLeft (w));
    top.removeFromLeft (4);
    powerKey.setBounds (top);
    c.removeFromTop (6);
    openKey.setBounds (c);
}

//==============================================================================
RackView::RackView (RackProcessor& p) : processor (p)
{
    badge = std::make_unique<rba::ActivationBadge> (*licence, activationStyle());
    badge->onClick = [this] { showActivation (true); };
    addAndMakeVisible (*badge);
    update = std::make_unique<rba::UpdateBanner> ("Pro Partner Rack", "propartnerrack", JucePlugin_VersionString,
                                                  rba::UpdateBanner::Style { Theme::surface, Theme::line, Theme::text, Theme::muted, Theme::amber });
    update->onVisibilityChanged = [this] { layoutChrome(); };
    addChildComponent (*update);
    rebuild();
    startTimerHz (8);
    if (! licence->isActivated())
        showActivation (true);
}

RackView::~RackView()
{
    activation.reset();
}

void RackView::showActivation (bool show)
{
    if (! show)
    {
        activation.reset();
        return;
    }
    if (activation == nullptr)
    {
        activation = std::make_unique<rba::ActivationPanel> (*licence, activationStyle());
        activation->onClose = [this]
        {
            juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<RackView> (this)]
            {
                if (safe != nullptr) safe->showActivation (false);
            });
        };
        addAndMakeVisible (*activation);
    }
    activation->setBounds (getLocalBounds());
    activation->toFront (false);
}

void RackView::layoutChrome()
{
    badge->setBounds (designWidth - 22 - 124, 9, 124, 26);
    if (update->isVisible())
    {
        const int w = juce::jmin (520, update->getIdealWidth());
        update->setBounds ((designWidth - w) / 2, designHeight - footerHeight + 2, w, footerHeight - 4);
    }
    if (activation != nullptr)
        activation->setBounds (getLocalBounds());
    repaint();
}

void RackView::rebuild()
{
    slots.clear();
    const auto order = processor.getOrder();
    int y = topHeight;
    for (size_t pos = 0; pos < order.size(); ++pos)
    {
        auto* s = slots.add (new RackSlot (processor, order[pos], (int) pos, processor.expandedUnit == order[pos]));
        addAndMakeVisible (s);
        s->setBounds (0, y, designWidth, s->getDesignHeight());
        y += s->getDesignHeight() + gap;
    }
    const int h = y - gap + footerHeight;
    const bool changed = h != designHeight;
    designHeight = h;
    setSize (designWidth, designHeight);
    layoutChrome();
    if (activation != nullptr)
        activation->toFront (false);
    if (changed && onHeightChanged)
        onHeightChanged();
}

void RackView::timerCallback()
{
    for (auto* s : slots)
        s->refresh();
}

void RackView::resized() {}

void RackView::paint (juce::Graphics& g)
{
    g.fillAll (Theme::bg);

    // Top bar: series name and the signal entry.
    auto top = juce::Rectangle<float> (0.0f, 0.0f, (float) designWidth, (float) topHeight).reduced (22.0f, 0.0f);
    g.setColour (Theme::legend);
    g.setFont (Rack::seriesFont (17.0f).withExtraKerningFactor (0.18f));
    g.drawText ("PRO PARTNER RACK", top, juce::Justification::centredLeft, false);
    g.setColour (Theme::scale);
    g.setFont (Theme::caps (8.5f, 0.22f));
    g.drawText (juce::String::fromUTF8 ("SIGNAL FLOWS TOP TO BOTTOM  \xc2\xb7  CLICK A STRIP TO OPEN IT"), top.withTrimmedRight (124.0f + 24.0f), juce::Justification::centredRight, false);

    // Signal entry, flow between slots and exit, drawn in the left ear column.
    const float earX = 10.0f + 19.0f;
    paintFlowArrow (g, earX, (float) topHeight - 12.0f, (float) topHeight);
    for (auto* s : slots)
        paintFlowArrow (g, earX, (float) s->getBottom(), (float) s->getBottom() + gap);

    // Footer
    auto foot = juce::Rectangle<float> (0.0f, (float) designHeight - footerHeight, (float) designWidth, (float) footerHeight).reduced (22.0f, 0.0f);
    g.setColour (Theme::faint);
    g.setFont (Theme::font (10.0f));
    g.drawText ("v" JucePlugin_VersionString, foot, juce::Justification::centredLeft, false);
    g.drawText ("Raz Burg AudioCrafts", foot, juce::Justification::centredRight, false);
    if (! update->isVisible())
    {
        g.setColour (Theme::muted);
        g.setFont (Theme::caps (8.0f, 0.2f));
        g.drawText ("OUT", foot, juce::Justification::centred, false);
    }
}

//==============================================================================
RackEditor::RackEditor (RackProcessor& p)
    : AudioProcessorEditor (p), processor (p), view (p)
{
    addAndMakeVisible (view);
    view.onHeightChanged = [this] { applyHeight(); };
    processor.layoutChanged.addChangeListener (this);
    setResizable (true, true);
    // Opens large (or at the size the user last chose), so knobs and text are easy to read.
    scale = openScale = rba::EditorSize::initialScale ("ProPartnerRack", RackView::designWidth, view.getDesignHeight(), 0.5f, 3.0f, p.wrapperType);
    rba::EditorSize::OnScreenCheck::attach (*this, "ProPartnerRack");
    applyHeight();
}

RackEditor::~RackEditor()
{
    // A size the user chose was already saved in resized(); the scale here may be one the rack
    // picked itself to fit a tall layout, which is not to be remembered.
    processor.layoutChanged.removeChangeListener (this);
}

void RackEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    view.rebuild();   // calls applyHeight() when the height changes
}

void RackEditor::applyHeight()
{
    // Everything here is the rack sizing itself, never a size the user chose: setResizeLimits()
    // alone already resizes the window (to the minimum, while it is still empty), and that must
    // neither change the scale the rack wants nor be saved as the user's size.
    const juce::ScopedValueSetter<bool> automatic (autoSizing, true);
    const int h = view.getDesignHeight();
    setResizeLimits (RackView::designWidth * 5 / 10, h * 5 / 10, RackView::designWidth * 3, h * 3);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) RackView::designWidth / (double) h);
    // Opening another unit makes the rack taller: keep it on the screen (the user can still make it
    // larger by hand; the wanted scale comes back when the rack is shorter again).
    float s = scale;
    if (const int maxH = rba::EditorSize::OnScreenCheck::maxFittingHeight (*this); maxH > 0 && h * s > (float) maxH)
        s = juce::jmax (0.5f, (float) maxH / (float) h);
    setSize (juce::roundToInt (RackView::designWidth * s), juce::roundToInt (h * s));
    resized();
}

void RackEditor::resized()
{
    const float current = getWidth() > 0 ? (float) getWidth() / (float) RackView::designWidth : scale;
    view.setTransform (juce::AffineTransform::scale (current));
    if (autoSizing)
        return;
    // The user (or the on-screen check) resized the window: that is the wanted scale from now on,
    // remembered straight away (some hosts keep the window alive when closed).
    scale = current;
    if (scale > 0.0f && std::abs (scale - openScale) > 0.01f)
        rba::EditorSize::rememberScaleSoon ("ProPartnerRack", scale);
}
