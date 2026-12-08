// Renders the Velum interface to image files, for previews, the website and layout checks.
// Usage: VelumScreenshot <out-dir> [mode 0 Single, 1 Dual, 2 Sense] [activate]
// VELUM_LAYOUT_JSON=<file> also writes the layout used by the 3D faceplate render.
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <rba/ActivationPanel.h>
#include <random>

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

static void set (VelumProcessor& p, const juce::String& id, float plain)
{
    auto* param = p.apvts.getParameter (id);
    param->setValueNotifyingHost (param->convertTo0to1 (plain));
}

static VelumView* findView (juce::Component& c)
{
    if (auto* v = dynamic_cast<VelumView*> (&c)) return v;
    for (auto* ch : c.getChildren()) if (auto* v = findView (*ch)) return v;
    return nullptr;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File outDir (argc > 1 ? juce::String (argv[1]) : juce::File::getCurrentWorkingDirectory().getFullPathName());
    const int mode = argc > 2 ? juce::jlimit (0, 2, juce::String (argv[2]).getIntValue()) : 2;
    keepActivation = argc > 3 && juce::String (argv[3]) == "activate";
    outDir.createDirectory();

    std::unique_ptr<VelumProcessor> proc (dynamic_cast<VelumProcessor*> (createPluginFilter()));
    set (*proc, ParamID::mode, (float) mode);
    set (*proc, ParamID::amount, 55.0f);
    set (*proc, ParamID::senseRange, 12.0f);
    if (std::getenv ("VELUM_SHOT_BANDKEYS") != nullptr)   // show Solo on band 2 and Bypass on band 1
    {
        set (*proc, ParamID::solo (1), 1.0f);
        if (mode > 0) set (*proc, ParamID::bypass (0), 1.0f);
    }

    const double sr = 48000.0;
    proc->setPlayConfigDetails (2, 2, sr, 512);
    proc->prepareToPlay (sr, 512);
    std::unique_ptr<juce::AudioProcessorEditor> editor (proc->createEditor());
    editor->setSize (VelumView::designWidth, VelumView::designHeight);
    auto* view = findView (*editor);

    // A synthetic voice: a sawtooth through vowel formants, alternating with noisy sibilants
    // (strong resonance at 6.5 kHz, weaker at 3.8 kHz), so Learn, the meters and the screen move.
    std::mt19937 rng (7);
    std::normal_distribution<float> noise (0.0f, 1.0f);
    juce::dsp::IIR::Filter<float> f1, f2, f3, s1, s2;
    f1.coefficients = juce::dsp::IIR::Coefficients<float>::makeBandPass (sr, 700.0, 2.0);
    f2.coefficients = juce::dsp::IIR::Coefficients<float>::makeBandPass (sr, 1200.0, 3.0);
    f3.coefficients = juce::dsp::IIR::Coefficients<float>::makeBandPass (sr, 2600.0, 4.0);
    s1.coefficients = juce::dsp::IIR::Coefficients<float>::makeBandPass (sr, 6500.0, 4.0);
    s2.coefficients = juce::dsp::IIR::Coefficients<float>::makeBandPass (sr, 3800.0, 3.0);
    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;
    long long n = 0;
    const int vowel = (int) (sr * 0.30), sib = (int) (sr * 0.15), cycle = vowel + sib;
    double phase = 0.0;
    const int blocks = (int) (sr * 16.0 / 512.0);   // long enough for Learn to finish
    for (int blk = 0; blk < blocks; ++blk)
    {
        for (int i = 0; i < 512; ++i, ++n)
        {
            const int t = (int) (n % cycle);
            float x;
            if (t < vowel)
            {
                const double hz = 200.0 * (1.0 + 0.01 * std::sin (n * 2.0 * juce::MathConstants<double>::pi * 5.0 / sr));
                phase += hz / sr;
                phase -= std::floor (phase);
                const float saw = (float) (2.0 * phase - 1.0);
                x = 0.5f * (f1.processSample (saw) + 0.7f * f2.processSample (saw) + 0.4f * f3.processSample (saw));
            }
            else
            {
                const float w = noise (rng);
                const float env = std::sin (juce::MathConstants<float>::pi * (float) (t - vowel) / (float) sib);
                x = env * (0.25f * s1.processSample (w) + 0.10f * s2.processSample (w) + 0.015f * w);
            }
            buf.setSample (0, i, x);
            buf.setSample (1, i, x * 0.97f);
        }
        proc->processBlock (buf, midi);
        if (view != nullptr && blk % 6 == 0)
            view->poll();
    }
    if (view != nullptr)
        view->poll();

    hideOverlays (*editor);
    if (auto* layoutOut = std::getenv ("VELUM_LAYOUT_JSON"))
        if (view != nullptr)
            juce::File (layoutOut).replaceWithText (view->layoutJson());

    if (auto* w = std::getenv ("SHOT_WIDTH"))   // the real size on a screen (e.g. 937 = 62 percent of a 1512 pt Mac)
        editor->setSize (juce::String (w).getIntValue(), juce::roundToInt (juce::String (w).getIntValue() * (double) VelumView::designHeight / VelumView::designWidth));
    for (float scale : { 1.0f, 2.0f })
    {
        auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, scale);
        const auto suffix = juce::String (keepActivation ? "-activate" : "") + (scale > 1.5f ? "-2x" : "");
        auto file = outDir.getChildFile ("velum-" + juce::String (mode) + suffix + ".png");
        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat().writeImageToStream (image, out);
    }
    editor.reset();
    return 0;
}
