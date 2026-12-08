// Renders the Matte interface to image files, for previews, the website and layout checks.
// Usage: MatteScreenshot <out-dir> [activate | sizetest]
// sizetest: opens the editor, resizes it, closes and reopens it, and checks the size was kept.
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <rba/ActivationPanel.h>
#include <random>
#include <iostream>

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

static MatteView* findView (juce::Component& c)
{
    if (auto* view = dynamic_cast<MatteView*> (&c)) return view;
    for (auto* child : c.getChildren())
        if (auto* v = findView (*child)) return v;
    return nullptr;
}

static void pump (juce::Component& c)
{
    if (auto* view = dynamic_cast<MatteView*> (&c)) { view->poll(); return; }
    for (auto* child : c.getChildren())
        pump (*child);
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File outDir (argc > 1 ? juce::String (argv[1]) : juce::File::getCurrentWorkingDirectory().getFullPathName());
    outDir.createDirectory();
    keepActivation = argc > 2 && juce::String (argv[2]) == "activate";

    std::unique_ptr<MatteProcessor> proc (dynamic_cast<MatteProcessor*> (createPluginFilter()));
    const double sr = 48000.0;
    proc->setPlayConfigDetails (2, 2, sr, 512);
    proc->prepareToPlay (sr, 512);
    if (argc > 2 && juce::String (argv[2]) == "sizetest")
    {
        int first = 0, chosen = 0, reopened = 0;
        {
            std::unique_ptr<juce::AudioProcessorEditor> e (proc->createEditor());
            first = e->getWidth();
            e->setSize (juce::roundToInt (first * 0.8), juce::roundToInt (e->getHeight() * 0.8));
            chosen = e->getWidth();
        }
        {
            std::unique_ptr<juce::AudioProcessorEditor> e (proc->createEditor());
            reopened = e->getWidth();
        }
        std::cout << "first open " << first << " px, resized to " << chosen << " px, reopened at " << reopened << " px" << std::endl;
        return std::abs (reopened - chosen) <= 2 ? 0 : 1;
    }

    std::unique_ptr<juce::AudioProcessorEditor> editor (proc->createEditor());
    editor->setSize (MatteView::designWidth, MatteView::designHeight);

    // A harsh vocal-like signal: sawtooth voice with vibrato and formants, a fixed resonance at
    // 3.1 kHz and bursts of harshness at 5.2 kHz.
    std::mt19937 rng (3);
    std::normal_distribution<float> noise (0.0f, 1.0f);
    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;
    double ph = 0.0;
    long long n = 0;
    juce::dsp::IIR::Filter<float> res, burst, f1, f2;
    res.coefficients = juce::dsp::IIR::Coefficients<float>::makePeakFilter (sr, 3100.0, 6.0, juce::Decibels::decibelsToGain (11.0f));
    burst.coefficients = juce::dsp::IIR::Coefficients<float>::makePeakFilter (sr, 5200.0, 5.0, juce::Decibels::decibelsToGain (12.0f));
    f1.coefficients = juce::dsp::IIR::Coefficients<float>::makePeakFilter (sr, 700.0, 2.0, juce::Decibels::decibelsToGain (8.0f));
    f2.coefficients = juce::dsp::IIR::Coefficients<float>::makePeakFilter (sr, 1250.0, 3.0, juce::Decibels::decibelsToGain (7.0f));

    auto runBlocks = [&] (int count)
    {
        for (int blk = 0; blk < count; ++blk)
        {
            for (int i = 0; i < 512; ++i, ++n)
            {
                const double t = (double) n / sr;
                const double f0 = 220.0 * (1.0 + 0.012 * std::sin (2.0 * juce::MathConstants<double>::pi * 5.5 * t)) * ((std::fmod (t, 4.0) < 2.0) ? 1.0 : 1.26);
                ph += f0 / sr;
                ph -= std::floor (ph);
                float x = (float) (2.0 * ph - 1.0) * 0.18f + 0.004f * noise (rng);
                const float env = (float) juce::jlimit (0.0, 1.0, 1.4 * std::sin (juce::MathConstants<double>::pi * std::fmod (t, 1.2) / 1.2));
                x = f2.processSample (f1.processSample (res.processSample (x)));
                const float b = burst.processSample (x);
                const bool inBurst = std::fmod (t, 3.0) > 2.0;
                x = (inBurst ? b : x) * env;
                buf.setSample (0, i, x);
                buf.setSample (1, i, x);
            }
            proc->processBlock (buf, midi);
            if (blk % 4 == 0)
                pump (*editor);
        }
    };

    // Learn for 10 s of programme, then keep playing so the screen shows the learned map at work.
    auto* len = proc->apvts.getParameter (ParamID::learnLength);
    len->setValueNotifyingHost (len->convertTo0to1 (0.0f));
    proc->startLearn();
    runBlocks (1200);
    proc->pollLearn();
    runBlocks (400);
    for (int i = 0; i < 40; ++i)
    {
        pump (*editor);
    }

    hideOverlays (*editor);
    // MATTE_LAYOUT_JSON=<file> writes the unit's layout for the 3D faceplate render (shared/obsidian/render3d).
    if (auto layout = juce::SystemStats::getEnvironmentVariable ("MATTE_LAYOUT_JSON", {}); layout.isNotEmpty())
        if (auto* view = findView (*editor))
            juce::File (layout).replaceWithText (view->layoutJson());
    if (auto* w = std::getenv ("SHOT_WIDTH"))   // the real size on a screen (e.g. 937 = 62 percent of a 1512 pt Mac)
        editor->setSize (juce::String (w).getIntValue(), juce::roundToInt (juce::String (w).getIntValue() * (double) MatteView::designHeight / MatteView::designWidth));
    for (float scale : { 1.0f, 2.0f })
    {
        auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, scale);
        const auto file = outDir.getChildFile (scale > 1.0f ? "matte-2x.png" : "matte.png");
        file.deleteFile();
        juce::FileOutputStream os (file);
        juce::PNGImageFormat().writeImageToStream (img, os);
    }
    std::printf ("nodes learned: %d\n", (int) proc->getNodes().size());
    for (auto& node : proc->getNodes())
        std::printf ("  %.0f Hz  excess %.1f dB  cut %.1f dB  width %.2f oct\n", node.hz, node.excessDb, node.cutDb, node.widthOct);
    // The learned map travels with the session.
    juce::MemoryBlock state;
    proc->getStateInformation (state);
    std::unique_ptr<MatteProcessor> copy (dynamic_cast<MatteProcessor*> (createPluginFilter()));
    copy->setStateInformation (state.getData(), (int) state.getSize());
    const bool same = copy->getNodes().size() == proc->getNodes().size()
                      && (copy->getNodes().empty() || std::abs (copy->getNodes()[0].hz - proc->getNodes()[0].hz) < 0.01f);
    std::printf ("map saved with the session: %s\n", same ? "ok" : "MISMATCH");
    editor.reset();
    return same ? 0 : 1;
}
