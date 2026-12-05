// Renders the Vertex interface to image files, for previews, the website and layout checks.
// Usage: VertexScreenshot <out-dir> [mode 0 Glass, 1 Ember] [skin 0-1] [activate]
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include "../Source/CompactView.h"
#include <rba/ActivationPanel.h>
#include <random>
#include "../Source/gui/Theme.h"

static bool keepActivation = false;

static void hideOverlays (juce::Component& c)
{
    if (keepActivation)
        return;
    for (auto* child : c.getChildren())
    {
        if (dynamic_cast<rba::ActivationPanel*> (child) != nullptr)
            child->setVisible (false);
        hideOverlays (*child);
    }
}

static void set (VertexProcessor& p, const juce::String& id, float plain)
{
    auto* param = p.apvts.getParameter (id);
    param->setValueNotifyingHost (param->convertTo0to1 (plain));
}

static void pump (juce::Component& c)
{
    if (auto* view = dynamic_cast<VertexView*> (&c)) { view->poll(); return; }
    for (auto* child : c.getChildren())
        pump (*child);
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File outDir (argc > 1 ? juce::String (argv[1]) : juce::File::getCurrentWorkingDirectory().getFullPathName());
    const int mode = argc > 2 ? juce::String (argv[2]).getIntValue() : 0;
    outDir.createDirectory();
    const int skin = argc > 3 ? juce::String (argv[3]).getIntValue() : 0;
    keepActivation = argc > 4 && juce::String (argv[4]) == "activate";
    Theme::applySkin (skin);

    std::unique_ptr<VertexProcessor> proc (dynamic_cast<VertexProcessor*> (createPluginFilter()));
    set (*proc, ParamID::mode, (float) juce::jlimit (0, 1, mode));
    set (*proc, ParamID::input, 7.0f);
    set (*proc, ParamID::ceiling, -1.0f);
    set (*proc, ParamID::bassProtect, 35.0f);
    set (*proc, ParamID::warmth, 45.0f);
    set (*proc, ParamID::width, 110.0f);
    set (*proc, ParamID::monoBass, 110.0f);

    const double sr = 48000.0;
    // VERTEX_BUS=7.1.4 (or 5.1, 9.1.6, ...): render the Immersive face on that speaker layout.
    int numCh = 2;
    juce::String suffixBus;
    if (auto* bus = std::getenv ("VERTEX_BUS"))
    {
        for (auto& set : rba::immersive::supportedSets())
            if (rba::immersive::Layout::describe (set) == juce::String (bus))
            {
                juce::AudioProcessor::BusesLayout l;
                l.inputBuses.add (set);
                l.outputBuses.add (set);
                proc->setBusesLayout (l);
                numCh = set.size();
                suffixBus = "-" + juce::String (bus);
            }
    }
    proc->setPlayConfigDetails (numCh, numCh, sr, 512);
    proc->prepareToPlay (sr, 512);
    std::unique_ptr<juce::AudioProcessorEditor> editor (proc->createEditor());
    editor->setSize (VertexView::designWidth, VertexView::designHeight);

    // Drum-like programme so the meters show realistic movement.
    std::mt19937 rng (5);
    std::normal_distribution<float> noise (0.0f, 1.0f);
    juce::AudioBuffer<float> buf (numCh, 512);
    juce::MidiBuffer midi;
    long long n = 0;
    const int beat = (int) (sr * 0.5);
    for (int blk = 0; blk < 1100; ++blk)
    {
        for (int i = 0; i < 512; ++i, ++n)
        {
            const int t = (int) (n % beat);
            const float env = std::exp (-(float) t / (float) (sr * 0.07));
            const double tw = 2.0 * juce::MathConstants<double>::pi;
            const float kick = 0.55f * env * (float) std::sin (tw * 52.0 * t / sr);
            const float swell = 0.75f + 0.25f * (float) std::sin (tw * 0.25 * n / sr);
            const float chord = swell * 0.07f * (float) (std::sin (tw * 220.0 * n / sr) + std::sin (tw * 277.2 * n / sr) + std::sin (tw * 329.6 * n / sr));
            const float bass = 0.16f * (float) std::sin (tw * 55.0 * n / sr);
            const float bed = 0.05f * noise (rng);
            buf.setSample (0, i, kick + bass + chord + bed);
            buf.setSample (1, i, kick + bass + chord * 0.9f + bed * 0.92f);
            for (int c = 2; c < numCh; ++c)   // the other speakers: quieter, each a little different
                buf.setSample (c, i, (0.35f + 0.04f * (float) (c % 5)) * (chord + bed) + (c == 3 ? kick + bass : 0.0f) * 0.8f);
        }
        proc->processBlock (buf, midi);
        if (blk % 6 == 0)
            pump (*editor);
    }
    // Finish on a beat so the needle shows some reduction.
    pump (*editor);

    hideOverlays (*editor);
    if (auto* layoutOut = std::getenv ("VERTEX_LAYOUT_JSON"))
    {
        std::function<VertexView* (juce::Component&)> find = [&] (juce::Component& c) -> VertexView*
        {
            if (auto* v = dynamic_cast<VertexView*> (&c)) return v;
            for (auto* ch : c.getChildren()) if (auto* v = find (*ch)) return v;
            return nullptr;
        };
        if (auto* view = find (*editor))
            juce::File (layoutOut).replaceWithText (view->layoutJson());
    }
    for (float scale : { 1.0f, 2.0f })
    {
        auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, scale);
        const auto suffix = juce::String (keepActivation ? "-activate" : "") + (scale > 1.5f ? "-2x" : "");
        auto file = outDir.getChildFile ("vertex-" + juce::String (mode) + "-skin" + juce::String (skin) + suffixBus + suffix + ".png");
        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat().writeImageToStream (image, out);
    }
    {
        // The collapsed rack strip.
        VertexCompact strip (*proc);
        strip.poll();
        if (auto* stripOut = std::getenv ("VERTEX_STRIP_JSON"))
            juce::File (stripOut).replaceWithText (strip.layoutJson());
        auto image = strip.createComponentSnapshot (strip.getLocalBounds(), true, 2.0f);
        auto file = outDir.getChildFile ("vertex-strip-" + juce::String (mode) + "-2x.png");
        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat().writeImageToStream (image, out);
    }
    editor.reset();
    return 0;
}
