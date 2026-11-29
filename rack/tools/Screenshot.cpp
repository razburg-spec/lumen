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
    proc->expandedUnit = -1;
    proc->layoutChanged.sendSynchronousChangeMessage();
    shoot ("rack-collapsed");

    // State round trip: order, bypass and the open unit survive.
    proc->moveUnit (1, -1);
    proc->setBypassed (0, true);
    proc->expandedUnit = 1;
    juce::MemoryBlock state;
    proc->getStateInformation (state);
    std::unique_ptr<RackProcessor> other (dynamic_cast<RackProcessor*> (createPluginFilter()));
    other->setStateInformation (state.getData(), (int) state.getSize());
    const auto o = other->getOrder();
    const bool ok = o.size() == 2 && o[0] == 1 && o[1] == 0 && other->isBypassed (0) && ! other->isBypassed (1) && other->expandedUnit == 1;
    std::cout << "state round trip " << (ok ? "OK" : "FAILED") << std::endl;
    proc->layoutChanged.sendSynchronousChangeMessage();
    shoot ("rack-reordered");

    editor.reset();
    return ok ? 0 : 1;
}
