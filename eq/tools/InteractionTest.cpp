// Checks the mouse and keyboard conventions of the Prism window by sending it synthetic mouse events.
// Build: cmake -DPRISM_INTERACTION_TEST=ON, target PrismInteractionTest. Run under a display (xvfb-run on Linux).
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <rba/ProSlider.h>
#include <rba/EditorSize.h>

static int failures = 0;

static void check (bool ok, const juce::String& what)
{
    std::cout << (ok ? "  ok    " : "  FAIL  ") << what << std::endl;
    if (! ok) ++failures;
}

static bool near (float a, float b, float tol) { return std::abs (a - b) <= tol; }

static float get (PrismProcessor& p, const juce::String& id)
{
    auto* prm = p.apvts.getParameter (id);
    return prm->convertFrom0to1 (prm->getValue());
}

static void set (PrismProcessor& p, const juce::String& id, float plain)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (plain));
}

template <typename T>
static void findAll (juce::Component& c, juce::Array<T*>& out)
{
    for (auto* child : c.getChildren())
    {
        if (auto* t = dynamic_cast<T*> (child)) out.add (t);
        findAll (*child, out);
    }
}

static const juce::ModifierKeys left (juce::ModifierKeys::leftButtonModifier);
static juce::ModifierKeys with (int extra) { return juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | extra); }

static juce::MouseEvent ev (juce::Component& c, juce::Point<float> pos, juce::ModifierKeys mods, juce::Point<float> down, int clicks = 1, bool dragged = false)
{
    const auto now = juce::Time::getCurrentTime();
    return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), pos, mods, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                             &c, &c, now, down, now, clicks, dragged);
}

struct PrismInteractionTest
{
    PrismProcessor& p;
    EqDisplay& d;

    void sync() { d.params = p.currentParams(); }

    void drag (juce::Point<float> from, juce::Point<float> to, int extraMods = 0)
    {
        sync();
        d.mouseDown (ev (d, from, with (extraMods), from));
        for (int i = 1; i <= 10; ++i)
            d.mouseDrag (ev (d, from + (to - from) * (float) i / 10.0f, with (extraMods), from, 1, true));
        d.mouseUp (ev (d, to, juce::ModifierKeys (extraMods), from, 1, true));
        sync();
    }

    void run()
    {
        std::cout << "Graph" << std::endl;

        // Double-click at the far left turns on the Low Cut there.
        sync();
        const juce::Point<float> farLeft { d.xForFreq (24.0f), d.yForGain (0.0f) - 40.0f };
        d.createdAt = 0;
        d.mouseDoubleClick (ev (d, farLeft, left, farLeft, 2));
        check (get (p, Band::id (Band::low, ParamID::on)) > 0.5f && get (p, Band::id (Band::low, ParamID::type)) < 0.5f,
               "double-click far left: Low Cut on");
        check (near (get (p, Band::id (Band::low, ParamID::freq)), 24.0f, 1.5f), "Low Cut at the clicked frequency");

        // Drag the flat overall curve up: a band appears there and follows the mouse.
        set (p, Band::id (Band::low, ParamID::on), 0.0f);
        sync();
        d.selectOnly (-1);
        const juce::Point<float> onCurve { d.xForFreq (700.0f), d.yForGain (0.0f) };
        drag (onCurve, onCurve.translated (0.0f, -60.0f));
        int created = -1;
        for (int b = 1; b <= 4; ++b)
            if (get (p, Band::id (b, ParamID::gain)) > 1.0f) created = b;
        check (created >= 0, "drag the curve up: a band is created");
        if (created >= 0)
            check (near (get (p, Band::id (created, ParamID::freq)), 700.0f, 40.0f), "  at the frequency where the curve was grabbed");

        // Several bands dragged together: gains scale relative to each other.
        set (p, Band::id (1, ParamID::freq), 150.0f);  set (p, Band::id (1, ParamID::gain), 6.0f);
        set (p, Band::id (2, ParamID::freq), 2000.0f); set (p, Band::id (2, ParamID::gain), 3.0f);
        set (p, Band::id (3, ParamID::gain), 0.0f);    set (p, Band::id (4, ParamID::gain), 0.0f);
        sync();
        d.selection = (1u << 1) | (1u << 2);
        d.selected = 1;
        const auto n1 = d.nodePosition (1);
        drag (n1, { n1.x, d.yForGain (9.0f) }, 0);
        // The press lands on an already-selected node, so the multi-selection stays and both move.
        check (near (get (p, Band::id (1, ParamID::gain)), 9.0f, 0.4f), "lead band +6 -> +9 dB");
        check (near (get (p, Band::id (2, ParamID::gain)), 4.5f, 0.4f), "other band scales +3 -> +4.5 dB (relative)");

        // Wheel over a band's colored area (not on its point) changes its Q.
        set (p, Band::id (2, ParamID::q), 1.0f);
        sync();
        d.selectOnly (-1);
        const juce::Point<float> inArea { d.xForFreq (2300.0f), d.yForGain (1.5f) };
        juce::MouseWheelDetails w; w.deltaX = 0.0f; w.deltaY = 0.25f; w.isReversed = false; w.isSmooth = false; w.isInertial = false;
        d.mouseWheelMove (ev (d, inArea, juce::ModifierKeys(), inArea), w);
        check (get (p, Band::id (2, ParamID::q)) > 1.2f, "wheel over the band's area changes Q");

        // Typed note names.
        check (near (rba::parseHz ("A4"), 440.0f, 0.01f), "typed A4 = 440 Hz");
        check (near (rba::parseHz ("C#2+13"), 69.3f * std::pow (2.0f, 13.0f / 1200.0f), 0.1f), "typed C#2+13");
        check (near (rba::parseHz ("2.5k"), 2500.0f, 0.01f) && near (rba::parseHz ("250 Hz"), 250.0f, 0.01f), "typed 2.5k / 250 Hz");

        // Copy / paste text round trip.
        const auto text = d.bandsToText (1u << 2);
        juce::SystemClipboard::copyTextToClipboard (text);
        if (juce::SystemClipboard::getTextFromClipboard() == text)
        {
            set (p, Band::id (2, ParamID::gain), -7.0f);
            sync();
            const auto bands = EqDisplay::clipboardBands();
            check (bands.size() == 1 && bands.front().first == 2, "clipboard holds band 2");
            p.history.performAsOneStep ([&] { d.applyBand (3, bands.front().second); });
            check (near (get (p, Band::id (3, ParamID::gain)), 4.5f, 0.1f), "paste onto another bell");
        }
        else
            std::cout << "  skip  copy/paste (no clipboard here)" << std::endl;
    }
};

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    std::unique_ptr<PrismProcessor> proc (dynamic_cast<PrismProcessor*> (createPluginFilter()));
    proc->setPlayConfigDetails (2, 2, 48000.0, 512);
    proc->prepareToPlay (48000.0, 512);
    std::unique_ptr<juce::AudioProcessorEditor> editor (proc->createEditor());
    editor->setSize (PrismView::designWidth, PrismView::designHeight);

    juce::Array<EqDisplay*> displays;
    findAll (*editor, displays);
    if (displays.isEmpty()) { std::cout << "no EqDisplay" << std::endl; return 1; }
    PrismInteractionTest { *proc, *displays[0] }.run();

    std::cout << "Knobs" << std::endl;
    juce::Array<rba::ProSlider*> sliders;
    findAll (*editor, sliders);
    rba::ProSlider* out = nullptr;
    for (auto* s : sliders)
        if (s->getParameter() != nullptr && s->getParameter()->getParameterID() == ParamID::output) out = s;
    check (out != nullptr, "Output knob found");
    if (out != nullptr)
    {
        auto& s = *out;
        auto* prm = s.getParameter();
        const auto c = s.getLocalBounds().getCentre().toFloat();
        auto dragKnob = [&] (float dy, int extra)
        {
            s.mouseDown (ev (s, c, with (extra), c));
            for (int i = 1; i <= 10; ++i)
                s.mouseDrag (ev (s, c.translated (0.0f, dy * (float) i / 10.0f), with (extra), c, 1, true));
            s.mouseUp (ev (s, c.translated (0.0f, dy), juce::ModifierKeys (extra), c, 1, true));
        };

        prm->setValueNotifyingHost (0.5f);
        dragKnob (-40.0f, 0);
        const float normal = prm->getValue() - 0.5f;
        prm->setValueNotifyingHost (0.5f);
        dragKnob (-40.0f, juce::ModifierKeys::shiftModifier);
        const float fine = prm->getValue() - 0.5f;
        check (normal > 0.15f, "drag up 40 px moves the knob");
        check (fine > 0.0f && fine < normal * 0.2f, "Shift + drag is fine");

        s.mouseDown (ev (s, c, with (juce::ModifierKeys::commandModifier), c));
        s.mouseUp (ev (s, c, juce::ModifierKeys::commandModifier, c));
        check (near (prm->getValue(), prm->getDefaultValue(), 1.0e-4f), "Cmd/Ctrl-click resets to default");

        s.mouseDoubleClick (ev (s, c, left, c, 2));
        juce::Array<juce::TextEditor*> eds;
        findAll (*s.getParentComponent(), eds);
        check (eds.size() == 1, "double-click opens a value box");
        if (eds.size() == 1)
        {
            eds[0]->setText ("-3.5", false);
            s.closeEntry (true);
            check (near (prm->convertFrom0to1 (prm->getValue()), -3.5f, 0.05f), "typed -3.5 dB is applied");
        }
        s.openEntry();
        eds.clear(); findAll (*s.getParentComponent(), eds);
        if (eds.size() == 1) { eds[0]->setText ("50%", false); s.closeEntry (true); }
        check (near (prm->getValue(), 0.5f, 0.01f), "typed 50% = halfway");
    }

    std::cout << "Window size" << std::endl;
    editor.reset();
    {
        auto f = rba::EditorSize::settingsFile();
        f->removeValue ("PrismScale2"); f->saveIfNeeded();
        std::unique_ptr<juce::AudioProcessorEditor> e1 (proc->createEditor());
        const int w0 = e1->getWidth();
        check (! rba::EditorSize::hasSavedSize ("Prism"), "opening alone saves nothing (" + juce::String (w0) + " px)");
        e1->setSize (juce::roundToInt (PrismView::designWidth * 1.1f), juce::roundToInt (PrismView::designHeight * 1.1f));
        e1.reset();
        std::unique_ptr<juce::AudioProcessorEditor> e2 (proc->createEditor());
        check (std::abs (e2->getWidth() - juce::roundToInt (PrismView::designWidth * 1.1f)) <= 2, "reopens at the size the user set");
        e2->setSize (juce::roundToInt (PrismView::designWidth * 0.9f), juce::roundToInt (PrismView::designHeight * 0.9f));
        e2.reset();
        std::unique_ptr<juce::AudioProcessorEditor> e3 (proc->createEditor());
        check (std::abs (e3->getWidth() - juce::roundToInt (PrismView::designWidth * 0.9f)) <= 2, "and again after a second resize");
    }

    std::cout << (failures == 0 ? "all passed" : juce::String (failures) + " failure(s)") << std::endl;
    editor.reset();
    return failures == 0 ? 0 : 1;
}
