// Renders the Pro Partner Rack window to PNG files (previews and layout checks).
// Usage: RackScreenshot <out-dir>
// Writes rack-open-<unit>.png for each unit opened and rack-collapsed.png (2x).
#include "../Source/RackProcessor.h"
#include "../Source/RackEditor.h"
#include <rba/ActivationPanel.h>
#include <random>
#include <map>

static void hideOverlays (juce::Component& c)
{
    for (auto* child : c.getChildren())
    {
        if (dynamic_cast<rba::ActivationPanel*> (child) != nullptr)
            child->setVisible (false);
        hideOverlays (*child);
    }
}

static void feed (RackProcessor& proc, int blocks, long long& n)
{
    const double sr = 48000.0;
    static std::mt19937 rng (5);
    std::normal_distribution<float> noise (0.0f, 1.0f);
    const int numCh = juce::jmax (1, proc.getTotalNumInputChannels());
    juce::AudioBuffer<float> buf (numCh, 512);
    juce::MidiBuffer midi;
    const int beat = (int) (sr * 0.5);
    for (int blk = 0; blk < blocks; ++blk)
    {
        for (int i = 0; i < 512; ++i, ++n)
        {
            const int t = (int) (n % beat);
            const float env = std::exp (-(float) t / (float) (sr * 0.07));
            const float kick = 0.8f * env * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 52.0 * t / sr);
            const float bed = 0.12f * noise (rng) + 0.2f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * n / sr);
            buf.setSample (0, i, kick + bed);
            buf.setSample (1, i, kick + bed * 0.92f);
            for (int c = 2; c < numCh; ++c)   // the other speakers: quieter, each a little different
                buf.setSample (c, i, (0.35f + 0.04f * (float) (c % 5)) * (kick + bed) * (c == 3 ? 1.6f : 1.0f));
        }
        proc.processBlock (buf, midi);
    }
}

static void set (juce::AudioProcessor& p, const juce::String& id, float plain)
{
    for (auto* param : p.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (param); r != nullptr && r->getParameterID() == id)
            r->setValueNotifyingHost (r->convertTo0to1 (plain));
}

namespace juce::detail { bool dispatchNextMessageOnSystemQueue (bool returnIfNoPendingMessages); }

static void pumpTimers (juce::Component& c)
{
    if (auto* p = dynamic_cast<UnitPanel*> (&c))
        p->refreshNow();
    for (auto* child : c.getChildren())
        pumpTimers (*child);
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File outDir (argc > 1 ? juce::String (argv[1]) : juce::File::getCurrentWorkingDirectory().getFullPathName());
    outDir.createDirectory();

    std::unique_ptr<RackProcessor> proc (dynamic_cast<RackProcessor*> (createPluginFilter()));
    // RACK_BUS=7.1.4 (or 5.1, 9.1.6, ...): run the rack and its units on that speaker layout.
    juce::String suffixBus;
    if (auto* bus = std::getenv ("RACK_BUS"))
    {
        for (auto& set : rba::immersive::supportedSets())
            if (rba::immersive::Layout::describe (set) == juce::String (bus))
            {
                juce::AudioProcessor::BusesLayout l;
                l.inputBuses.add (set);
                l.outputBuses.add (set);
                if (proc->setBusesLayout (l))
                    suffixBus = "-" + juce::String (bus);
            }
    }
    else
        proc->setPlayConfigDetails (2, 2, 48000.0, 512);
    proc->setRateAndBufferSizeDetails (48000.0, 512);
    proc->prepareToPlay (48000.0, 512);
    for (int u = 0; u < proc->getNumUnits(); ++u)
    {
        auto& up = proc->getUnit (u).getProcessor();
        std::cout << proc->getUnit (u).getKey() << ": " << rba::immersive::Layout::describe (up.getChannelLayoutOfBus (false, 0))
                  << ", latency " << up.getLatencySamples() << std::endl;
    }
    std::cout << "latency " << proc->getLatencySamples() << " samples" << std::endl;
    if (std::getenv ("RACK_AUDIT") != nullptr)
    {
        // Every parameter of every unit at five settings: the output must stay finite, within the
        // ceiling where there is one, and each control must change something (or be listed).
        const double sr = 48000.0;
        const int len = (int) (sr * 3.0), blockSize = 512;
        juce::AudioBuffer<float> src (2, len);
        {
            std::mt19937 rng (11);
            std::normal_distribution<float> noise (0.0f, 1.0f);
            const int beat = (int) (sr * 0.5);
            for (int i = 0; i < len; ++i)
            {
                const int t = i % beat;
                const float env = std::exp (-(float) t / (float) (sr * 0.07));
                const float kick = 0.7f * env * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 52.0 * t / sr);
                const float hat = (t % (beat / 2) < 1500 ? 0.25f : 0.03f) * noise (rng);
                const float tone = 0.18f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * i / sr);
                const float side = 0.12f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 1330.0 * i / sr);
                src.setSample (0, i, kick + hat + tone + side);
                src.setSample (1, i, kick + 0.8f * hat + tone - side);
            }
        }
        int problems = 0;
        for (int u = 0; u < proc->getNumUnits(); ++u)
        {
            auto& p = proc->getUnit (u).getProcessor();
            const auto key = proc->getUnit (u).getKey();
            auto params = p.getParameters();
            auto resetAll = [&] { for (auto* q : params) q->setValueNotifyingHost (q->getDefaultValue()); };
            auto run = [&] (juce::AudioBuffer<float>& out)
            {
                p.setPlayConfigDetails (2, 2, sr, blockSize);
                p.prepareToPlay (sr, blockSize);
                p.reset();
                out.makeCopyOf (src);
                juce::MidiBuffer midi;
                for (int pos = 0; pos < len; pos += blockSize)
                {
                    const int num = juce::jmin (blockSize, len - pos);
                    juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, pos, num);
                    p.processBlock (view, midi);
                }
            };
            auto diff = [&] (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
            {
                double d = 0.0;
                for (int c = 0; c < 2; ++c) for (int i = len / 2; i < len; ++i) d = std::max (d, (double) std::abs (a.getSample (c, i) - b.getSample (c, i)));
                return d;
            };
            juce::AudioBuffer<float> ref, out;
            resetAll();
            run (ref);
            std::printf ("== %s: %d parameters, latency %d, default peak %.2f dBFS\n", key.toRawUTF8(), params.size(), p.getLatencySamples(),
                         juce::Decibels::gainToDecibels (ref.getMagnitude (len / 2, len / 2)));
            // Controls that only act when another one is set: prerequisites (plain values) for the sweep.
            const std::map<juce::String, std::vector<std::pair<juce::String, float>>> needs {
                { "gravity/syncNote", { { "releaseMode", 2.0f } } },
                { "vertex/warmth", { { "mode", 1.0f } } }, { "vertex/bassFreq", { { "bassProtect", 60.0f } } },
                { "vertex/levelMatch", { { "input", 9.0f } } }, { "razor/levelMatch", { { "drive", 9.0f } } },
                { "razor/split", { { "transient", 6.0f }, { "body", 3.0f } } },
                { "razor/transient", { { "split", 1.0f } } }, { "razor/body", { { "split", 1.0f } } }, { "razor/speed", { { "split", 1.0f }, { "transient", 8.0f } } },
                { "razor/crossover", { { "bands", 1.0f }, { "lowBand", -6.0f } } }, { "razor/lowBand", { { "bands", 1.0f } } }, { "razor/highBand", { { "bands", 1.0f } } } };
            auto setPlain = [&] (const juce::String& id, float plain)
            {
                for (auto* q : params) if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (q); r && r->getParameterID() == id) r->setValueNotifyingHost (r->convertTo0to1 (plain));
            };
            for (auto* q : params)
            {
                auto* w = dynamic_cast<juce::AudioProcessorParameterWithID*> (q);
                const auto need = needs.find (key + "/" + (w != nullptr ? w->getParameterID() : juce::String()));
                if (need == needs.end()) continue;
                double maxDiff = 0.0;
                for (float v : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
                {
                    resetAll(); for (auto& [id, plain] : need->second) setPlain (id, plain);
                    run (ref);
                    for (float v2 : { 0.0f, 1.0f }) { if (juce::approximatelyEqual (v, v2)) continue; }
                    resetAll(); for (auto& [id, plain] : need->second) setPlain (id, plain);
                    q->setValueNotifyingHost (v);
                    run (out);
                    if (v == 0.0f) { juce::AudioBuffer<float> base; base.makeCopyOf (out); ref.makeCopyOf (base); }
                    maxDiff = std::max (maxDiff, diff (out, ref));
                }
                std::printf ("  with prerequisites: %-12s change %8.5f%s\n", w->getParameterID().toRawUTF8(), maxDiff, maxDiff < 1.0e-4 ? "  NO EFFECT" : "");
            }
            for (auto* q : params)
            {
                auto* w = dynamic_cast<juce::AudioProcessorParameterWithID*> (q);
                if (w == nullptr || ! q->isAutomatable() || ((q->getCategory() & 0xffff0000) >> 16) == 2) continue;
                double maxDiff = 0.0;
                juce::String notes;
                for (float v : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
                {
                    resetAll();
                    q->setValueNotifyingHost (v);
                    run (out);
                    bool finite = true;
                    for (int c = 0; c < 2; ++c) for (int i = 0; i < len; ++i) finite = finite && std::isfinite (out.getSample (c, i));
                    const float peakDb = juce::Decibels::gainToDecibels (out.getMagnitude (len / 2, len / 2), -200.0f);
                    if (! finite) { notes << " NaN@" << v; ++problems; }
                    if (peakDb > 6.0f) { notes << " loud@" << v << "=" << juce::String (peakDb, 1) << "dB"; }
                    if (key == "vertex" && peakDb > 0.05f) { notes << " over-ceiling@" << v << "=" << juce::String (peakDb, 2); ++problems; }
                    if (peakDb < -80.0f) notes << " silent@" << v;
                    maxDiff = std::max (maxDiff, diff (out, ref));
                }
                std::printf ("  %-14s %-28s change %8.5f%s%s\n", w->getParameterID().toRawUTF8(), q->getName (28).toRawUTF8(), maxDiff,
                             maxDiff < 1.0e-6 ? "  NO EFFECT" : "", notes.toRawUTF8());
            }
            resetAll();
        }
        std::printf ("audit: %d problems\n", problems);
        return 0;
    }
    long long n = 0;
    for (int u = 0; u < proc->getNumUnits(); ++u)
    {
        auto& p = proc->getUnit (u).getProcessor();
        if (proc->getUnit (u).getKey() == "gravity") { set (p, "threshold", -20.0f); set (p, "ratio", 4.0f); set (p, "makeup", 3.0f); }
        if (proc->getUnit (u).getKey() == "vertex")  { set (p, "input", 6.0f); set (p, "ceiling", -1.0f); set (p, "bassProtect", 35.0f); }
        if (proc->getUnit (u).getKey() == "razor")   { set (p, "drive", 4.0f); set (p, "ceiling", -0.5f); }
    }

    std::unique_ptr<juce::AudioProcessorEditor> editor (proc->createEditor());
    auto shoot = [&] (const juce::String& name)
    {
        for (int i = 0; i < 60; ++i)
        {
            feed (*proc, 5, n);
            pumpTimers (*editor);
        }
        hideOverlays (*editor);
        editor->setSize (RackView::designWidth, editor->getHeight() * RackView::designWidth / juce::jmax (1, editor->getWidth()));
        auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f);
        auto file = outDir.getChildFile (name + suffixBus + ".png");
        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat().writeImageToStream (image, out);
        std::cout << file.getFullPathName() << " " << image.getWidth() << "x" << image.getHeight() << std::endl;
    };

    for (int u = 0; u < proc->getNumUnits(); ++u)
    {
        proc->expandedUnit = u;
        proc->layoutChanged.sendSynchronousChangeMessage();
        shoot ("rack-open-" + proc->getUnit (u).getKey());
    }
    if (std::getenv ("RACK_PERSIST_TEST") != nullptr)
    {
        // Open, resize, close, reopen: the size must come back (and the first opening must be the
        // computed default, not the minimum).
        editor.reset();
        auto open = [&] { std::unique_ptr<juce::AudioProcessorEditor> e (proc->createEditor()); return e; };
        auto e1 = open();
        std::printf ("first open %dx%d (scale %.3f)\n", e1->getWidth(), e1->getHeight(), e1->getWidth() / (float) RackView::designWidth);
        const int firstW = e1->getWidth();
        e1->setSize (juce::roundToInt (firstW * 0.85f), juce::roundToInt (e1->getHeight() * 0.85f));
        const int chosenW = e1->getWidth();
        std::printf ("user resized to %dx%d\n", e1->getWidth(), e1->getHeight());
        e1.reset();
        auto e2 = open();
        std::printf ("reopened %dx%d\n", e2->getWidth(), e2->getHeight());
        const bool ok = firstW > RackView::designWidth * 6 / 10 && std::abs (e2->getWidth() - chosenW) <= 2;
        std::printf ("persist test: %s\n", ok ? "OK" : "FAILED");
        e2.reset();
        return ok ? 0 : 1;
    }
    if (std::getenv ("RACK_BUTTON_TEST") != nullptr)
    {
        // Host-like checks of the Razor On buttons inside the rack, with a real message loop.
        auto pumpMessages = [&]
        {
            for (int i = 0; i < 200; ++i)
                if (! juce::detail::dispatchNextMessageOnSystemQueue (true)) break;
        };
        proc->expandedUnit = 2;
        proc->layoutChanged.sendSynchronousChangeMessage();
        for (int i = 0; i < 5; ++i) { feed (*proc, 5, n); pumpTimers (*editor); }
        editor->setVisible (true);
        auto& rp = proc->getUnit (2).getProcessor();
        auto inner = [&] (const char* id) -> juce::AudioProcessorParameter* { for (auto* p : rp.getParameters()) if (auto* w = dynamic_cast<juce::AudioProcessorParameterWithID*> (p); w && w->getParameterID() == id) return p; return nullptr; };
        auto outer = [&] (const juce::String& id) -> juce::AudioProcessorParameter* { for (auto* p : proc->getParameters()) if (auto* w = dynamic_cast<juce::AudioProcessorParameterWithID*> (p); w && w->getParameterID() == id) return p; return nullptr; };
        std::vector<juce::Button*> ons;
        std::vector<juce::Component*> transientKnob;
        std::function<void (juce::Component&)> collect = [&] (juce::Component& c)
        {
            if (auto* b = dynamic_cast<juce::Button*> (&c)) if (b->getButtonText() == "On" && b->isVisible() && b->getParentComponent()->isVisible()) ons.push_back (b);
            for (auto* ch : c.getChildren()) collect (*ch);
        };
        collect (*editor);
        std::printf ("found %d On buttons\n", (int) ons.size());
        auto show = [&] (const char* what)
        {
            pumpMessages();
            std::printf ("%-34s split=%.0f bands=%.0f buttons:", what, inner ("split")->getValue(), inner ("bands")->getValue());
            for (auto* b : ons) std::printf (" %d", (int) b->getToggleState());
            std::printf ("\n");
        };
        // A host that, like the AAX wrapper, writes values back through the published parameter.
        auto hostSet = [&] (const juce::String& id, float v)
        {
            auto* p = outer (id);
            if (! juce::approximatelyEqual (v, p->getValue())) { p->setValue (v); p->sendValueChangedMessageToListeners (v); }
        };
        show ("start");
        for (int k = 0; k < 2; ++k)
            for (size_t i = 0; i < ons.size(); ++i)
            {
                ons[i]->triggerClick();
                show (i == 0 ? "click Transient On" : "click Bands On");
            }
        hostSet ("razor_split", 1.0f); show ("host sets split 1");
        hostSet ("razor_split", 0.0f); show ("host sets split 0");
        ons[0]->triggerClick(); show ("click Transient On");
        hostSet ("razor_split", 0.0f); show ("host snaps split back to 0");
        ons[0]->triggerClick(); show ("click Transient On again");

        // What the user sees after each click: lamps and greyed-out knobs, unit by unit.
        auto unitOf = [] (juce::Component* c) -> juce::String
        {
            for (; c != nullptr; c = c->getParentComponent())
            {
                const juce::String n (typeid (*c).name());
                if (n.contains ("7gravity")) return "gravity";
                if (n.contains ("6vertex")) return "vertex";
                if (n.contains ("5razor")) return "razor";
            }
            return {};
        };
        auto findButton = [&] (const juce::String& unit, const juce::String& text, bool emptyToggle = false) -> juce::Button*
        {
            juce::Button* found = nullptr;
            std::function<void (juce::Component&)> walk = [&] (juce::Component& c)
            {
                if (auto* b = dynamic_cast<juce::Button*> (&c))
                    if (b->isVisible() && unitOf (b) == unit && (emptyToggle ? (dynamic_cast<juce::ToggleButton*> (b) != nullptr && b->getButtonText().isEmpty()) : b->getButtonText() == text))
                        if (found == nullptr || b->getWidth() * b->getHeight() > found->getWidth() * found->getHeight()) found = b;
                for (auto* ch : c.getChildren()) walk (*ch);
            };
            walk (*editor);
            return found;
        };
        auto disabledKnobs = [&] (const juce::String& unit)
        {
            juce::StringArray names;
            std::function<void (juce::Component&)> walk = [&] (juce::Component& c)
            {
                if (auto* sl = dynamic_cast<juce::Slider*> (&c))
                    if (sl->isShowing() || sl->getParentComponent()->isVisible())
                        if (! sl->isEnabled() && unitOf (sl) == unit) names.add (sl->getParentComponent()->getName().isNotEmpty() ? sl->getParentComponent()->getName() : juce::String (sl->getX()));
                for (auto* ch : c.getChildren()) walk (*ch);
            };
            walk (*editor);
            return names.size();
        };
        int failures = 0;
        auto expect = [&] (bool good, const char* what) { std::printf ("  %-60s %s\n", what, good ? "OK" : "WRONG"); failures += good ? 0 : 1; };
        auto innerOf = [&] (int unit, const char* id) -> juce::AudioProcessorParameter*
        { for (auto* q : proc->getUnit (unit).getProcessor().getParameters()) if (auto* w = dynamic_cast<juce::AudioProcessorParameterWithID*> (q); w && w->getParameterID() == id) return q; return nullptr; };
        auto expand = [&] (int u) { proc->expandedUnit = u; proc->layoutChanged.sendSynchronousChangeMessage(); for (int i = 0; i < 3; ++i) { feed (*proc, 5, n); pumpTimers (*editor); } pumpMessages(); };

        // Razor: a section that is on is never greyed out.
        expand (2);
        for (int k = 0; k < 4; ++k)
        {
            ons[(size_t) (k % 2)]->triggerClick(); pumpMessages();
            const bool tb = innerOf (2, "split")->getValue() > 0.5f, bd = innerOf (2, "bands")->getValue() > 0.5f;
            const int grey = disabledKnobs ("razor");
            std::printf ("razor split=%d bands=%d lamps=%d%d greyed knobs=%d\n", tb, bd, (int) ons[0]->getToggleState(), (int) ons[1]->getToggleState(), grey);
            expect (ons[0]->getToggleState() == tb && ons[1]->getToggleState() == bd, "razor lamps match the sections");
            expect (grey == (tb ? 0 : 3) + (bd ? 0 : 3), "razor greys out exactly the sections that are off");
        }

        // Gravity: the lamp clicked is the one that lights, and the mode follows it.
        expand (0);
        auto* autoB = findButton ("gravity", "Auto");
        auto* syncB = findButton ("gravity", "Sync");
        expect (autoB != nullptr && syncB != nullptr, "gravity Auto and Sync found");
        if (autoB != nullptr && syncB != nullptr)
        {
            juce::Button* seq[] = { syncB, autoB, syncB, syncB, autoB, autoB, syncB };
            for (auto* b : seq)
            {
                b->triggerClick(); pumpMessages();
                const int m = juce::roundToInt (innerOf (0, "releaseMode")->getValue() * 2.0f);
                std::printf ("gravity click %-4s mode=%d lamps auto=%d sync=%d\n", b->getButtonText().toRawUTF8(), m, (int) autoB->getToggleState(), (int) syncB->getToggleState());
                expect (autoB->getToggleState() == (m == 1) && syncB->getToggleState() == (m == 2), "gravity lamps match the release mode");
            }
        }

        // Vertex: Warmth greyed out only in Glass; Linear Phase turns on and off.
        expand (1);
        auto* modeB = findButton ("vertex", {}, true);
        auto* linB = findButton ("vertex", "Linear Phase");
        expect (modeB != nullptr && linB != nullptr, "vertex Mode and Linear Phase found");
        if (modeB != nullptr && linB != nullptr)
        {
            for (int k = 0; k < 3; ++k)
            {
                modeB->triggerClick(); pumpMessages();
                const bool ember = innerOf (1, "mode")->getValue() > 0.5f;
                const int grey = disabledKnobs ("vertex");
                std::printf ("vertex mode=%s greyed knobs=%d\n", ember ? "Ember" : "Glass", grey);
                expect (grey == (ember ? 0 : 1), "vertex Warmth greyed out exactly in Glass");
            }
            for (int k = 0; k < 4; ++k)
            {
                linB->triggerClick(); pumpMessages();
                const bool lin = innerOf (1, "phase")->getValue() < 0.5f;
                std::printf ("vertex linear phase=%d lamp=%d\n", (int) lin, (int) linB->getToggleState());
                expect (lin == linB->getToggleState(), "vertex Linear Phase lamp matches");
            }
        }
        std::printf ("button test: %s (%d wrong)\n", failures == 0 ? "ALL OK" : "FAILED", failures);
        return failures == 0 ? 0 : 1;
    }
    proc->expandedUnit = -1;
    proc->layoutChanged.sendSynchronousChangeMessage();
    shoot ("rack-collapsed");

    // A new rack starts Gravity, Razor, Vertex.
    bool ok = proc->getOrder() == std::vector<int> { 0, 2, 1 };
    std::cout << "start order " << (ok ? "OK" : "FAILED") << std::endl;

    // State round trip: order, bypass and the open unit survive.
    proc->moveUnit (1, -1);
    proc->setBypassed (0, true);
    proc->expandedUnit = 1;
    juce::MemoryBlock state;
    proc->getStateInformation (state);
    std::unique_ptr<RackProcessor> other (dynamic_cast<RackProcessor*> (createPluginFilter()));
    other->setStateInformation (state.getData(), (int) state.getSize());
    const auto o = other->getOrder();
    const bool rt = o == std::vector<int> { 0, 1, 2 } && other->isBypassed (0) && ! other->isBypassed (1) && other->expandedUnit == 1;
    std::cout << "state round trip " << (rt ? "OK" : "FAILED") << std::endl;
    ok = ok && rt;

    // A session saved before Razor existed (order "gravity,vertex") opens with its chain untouched
    // and Razor added at the end.
    {
        auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
        bool legacyOk = xml != nullptr;
        if (legacyOk)
        {
            xml->setAttribute ("order", "vertex,gravity");
            for (auto* e : xml->getChildWithTagNameIterator ("Unit"))
                if (e->getStringAttribute ("key") == "razor") { xml->removeChildElement (e, true); break; }
            juce::MemoryBlock old;
            juce::AudioProcessor::copyXmlToBinary (*xml, old);
            std::unique_ptr<RackProcessor> legacy (dynamic_cast<RackProcessor*> (createPluginFilter()));
            legacy->setStateInformation (old.getData(), (int) old.getSize());
            legacyOk = legacy->getOrder() == std::vector<int> { 1, 0, 2 } && legacy->isBypassed (0);
        }
        std::cout << "session from before Razor " << (legacyOk ? "OK" : "FAILED") << std::endl;
        ok = ok && legacyOk;
    }
    proc->layoutChanged.sendSynchronousChangeMessage();
    shoot ("rack-reordered");

    // Host automation: the rack publishes every unit parameter and passes values both ways.
    {
        juce::AudioProcessorParameter* hostThreshold = nullptr;
        juce::AudioProcessorParameter* hostBypass = nullptr;
        int published = 0;
        for (auto* p : proc->getParameters())
            if (auto* w = dynamic_cast<juce::AudioProcessorParameterWithID*> (p))
            {
                ++published;
                if (w->getParameterID() == "gravity_threshold") hostThreshold = p;
                if (w->getParameterID() == "rack_vertex_bypass") hostBypass = p;
            }
        auto& gravity = proc->getUnit (0).getProcessor();
        juce::AudioProcessorParameter* inner = nullptr;
        for (auto* p : gravity.getParameters())
            if (auto* w = dynamic_cast<juce::AudioProcessorParameterWithID*> (p); w != nullptr && w->getParameterID() == "threshold")
                inner = p;
        bool autoOk = hostThreshold != nullptr && inner != nullptr && hostBypass != nullptr;
        if (autoOk)
        {
            hostThreshold->setValue (0.25f);                       // host -> unit
            autoOk = std::abs (inner->getValue() - 0.25f) < 1e-4f;
            struct Spy : juce::AudioProcessorParameter::Listener
            {
                float last = -1.0f;
                void parameterValueChanged (int, float v) override { last = v; }
                void parameterGestureChanged (int, bool) override {}
            } spy;
            hostThreshold->addListener (&spy);
            inner->setValueNotifyingHost (0.6f);                   // unit knob -> host
            autoOk = autoOk && std::abs (spy.last - 0.6f) < 1e-4f && std::abs (hostThreshold->getValue() - 0.6f) < 1e-4f;
            hostThreshold->removeListener (&spy);
            hostBypass->setValue (1.0f);
            autoOk = autoOk && proc->isBypassed (1);
            hostBypass->setValue (0.0f);
        }
        std::cout << "host parameters " << published << ", automation " << (autoOk ? "OK" : "FAILED") << std::endl;
        ok = ok && autoOk;
    }

    editor.reset();
    return ok ? 0 : 1;
}
