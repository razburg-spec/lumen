// Renders the Gravity interface to image files, for previews, the website and layout checks.
// Usage: GravityScreenshot <out-dir> [mode 0-4] [skin 0-2] [activate]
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

static void set (GravityProcessor& p, const juce::String& id, float plain)
{
    auto* param = p.apvts.getParameter (id);
    param->setValueNotifyingHost (param->convertTo0to1 (plain));
}

static void pump (juce::Component& c)
{
    if (auto* view = dynamic_cast<GravityView*> (&c)) { view->poll(); return; }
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

    std::unique_ptr<GravityProcessor> proc (dynamic_cast<GravityProcessor*> (createPluginFilter()));
    set (*proc, ParamID::mode, (float) mode);
    set (*proc, ParamID::threshold, -18.0f);
    set (*proc, ParamID::ratio, 4.0f);        // 4:1
    set (*proc, ParamID::attack, 4.0f);       // 10 ms
    set (*proc, ParamID::releaseMode, 2.0f);  // Sync
    set (*proc, ParamID::syncNote, 6.0f);     // 1/8
    set (*proc, ParamID::detector, 35.0f);
    set (*proc, ParamID::scHpf, 90.0f);
    set (*proc, ParamID::color, 30.0f);
    set (*proc, ParamID::mix, 85.0f);
    set (*proc, ParamID::makeup, 3.0f);

    const double sr = 48000.0;
    // GRAVITY_BUS=7.1.4 (or 5.1, 9.1.6, ...): render the Immersive face on that speaker layout.
    int numCh = 2;
    juce::String suffixBus;
    if (auto* bus = std::getenv ("GRAVITY_BUS"))
    {
        for (auto& set : rba::immersive::supportedSets())
            if (rba::immersive::Layout::describe (set) == juce::String (bus))
            {
                auto l = proc->getBusesLayout();
                l.inputBuses.getReference (0) = set;
                l.outputBuses.getReference (0) = set;
                proc->setBusesLayout (l);
                numCh = set.size();
                suffixBus = "-" + juce::String (bus);
            }
    }
    proc->setPlayConfigDetails (numCh, numCh, sr, 512);
    proc->prepareToPlay (sr, 512);
    std::unique_ptr<juce::AudioProcessorEditor> editor (proc->createEditor());
    editor->setSize (GravityView::designWidth, GravityView::designHeight);

    // Drum-like programme so the meters show realistic movement.
    std::mt19937 rng (5);
    std::normal_distribution<float> noise (0.0f, 1.0f);
    juce::AudioBuffer<float> buf (numCh, 512);
    juce::MidiBuffer midi;
    long long n = 0;
    const int beat = (int) (sr * 0.5);
    for (int blk = 0; blk < 420; ++blk)
    {
        for (int i = 0; i < 512; ++i, ++n)
        {
            const int t = (int) (n % beat);
            const float env = std::exp (-(float) t / (float) (sr * 0.07));
            const float kick = 0.8f * env * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 52.0 * t / sr);
            const float bed = 0.09f * noise (rng);
            buf.setSample (0, i, kick + bed);
            buf.setSample (1, i, kick + bed * 0.92f);
            for (int c = 2; c < numCh; ++c)   // the other speakers: quieter, each a little different
                buf.setSample (c, i, (0.35f + 0.04f * (float) (c % 5)) * (kick + bed) * (c == 3 ? 1.6f : 1.0f));
        }
        proc->processBlock (buf, midi);
        if (blk % 6 == 0)
            pump (*editor);
    }
    // Finish on a beat so the needle shows some reduction.
    pump (*editor);

    hideOverlays (*editor);
    if (auto* layoutOut = std::getenv ("GRAVITY_LAYOUT_JSON"))
    {
        std::function<GravityView* (juce::Component&)> find = [&] (juce::Component& c) -> GravityView*
        {
            if (auto* v = dynamic_cast<GravityView*> (&c)) return v;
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
        auto file = outDir.getChildFile ("gravity-" + juce::String (mode) + "-skin" + juce::String (skin) + suffixBus + suffix + ".png");
        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat().writeImageToStream (image, out);
    }
    {
        // The collapsed rack strip.
        GravityCompact strip (*proc);
        strip.poll();
        if (auto* stripOut = std::getenv ("GRAVITY_STRIP_JSON"))
            juce::File (stripOut).replaceWithText (strip.layoutJson());
        auto image = strip.createComponentSnapshot (strip.getLocalBounds(), true, 2.0f);
        auto file = outDir.getChildFile ("gravity-strip-" + juce::String (mode) + "-2x.png");
        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat().writeImageToStream (image, out);
    }
    editor.reset();
    return 0;
}
