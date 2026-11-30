// Renders the Pro Partner Rack window to PNG files (previews and layout checks).
// Usage: RackScreenshot <out-dir>
// Writes rack-open-<unit>.png for each unit opened and rack-collapsed.png (2x).
#include "../Source/RackProcessor.h"
#include "../Source/RackEditor.h"
#include <rba/ActivationPanel.h>
#include <random>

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
    juce::AudioBuffer<float> buf (2, 512);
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
    proc->setPlayConfigDetails (2, 2, 48000.0, 512);
    proc->prepareToPlay (48000.0, 512);
    std::cout << "latency " << proc->getLatencySamples() << " samples" << std::endl;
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
        auto file = outDir.getChildFile (name + ".png");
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
    if (std::getenv ("RACK_BUTTON_TEST") != nullptr)
    {
        proc->expandedUnit = 2;
        proc->layoutChanged.sendSynchronousChangeMessage();
        for (int i = 0; i < 5; ++i) { feed (*proc, 5, n); pumpTimers (*editor); }
        auto& rp = proc->getUnit (2).getProcessor();
        auto val = [&] (const char* id) { for (auto* p : rp.getParameters()) if (auto* w = dynamic_cast<juce::AudioProcessorParameterWithID*> (p); w && w->getParameterID() == id) return p->getValue(); return -1.0f; };
        std::vector<juce::Button*> ons;
        std::function<void (juce::Component&)> collect = [&] (juce::Component& c)
        {
            if (auto* b = dynamic_cast<juce::Button*> (&c)) if (b->getButtonText() == "On" && b->isVisible() && b->getParentComponent()->isVisible()) ons.push_back (b);
            for (auto* ch : c.getChildren()) collect (*ch);
        };
        collect (*editor);
        std::printf ("found %d On buttons\n", (int) ons.size());
        for (int k = 0; k < 2; ++k)
            for (size_t i = 0; i < ons.size(); ++i)
            {
                ons[i]->setToggleState (! ons[i]->getToggleState(), juce::sendNotificationSync);
                for (int j = 0; j < 3; ++j) { feed (*proc, 2, n); pumpTimers (*editor); }
                std::printf ("click %d: split=%.0f bands=%.0f buttons:", (int) i, val ("split"), val ("bands"));
                for (auto* b : ons) std::printf (" %d", (int) b->getToggleState());
                std::printf ("\n");
            }
        return 0;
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
