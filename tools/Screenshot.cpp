// Renders the Lumen interface to image files, for the website and for checking the layout.
// Usage: LumenScreenshot <out-dir>
// Writes lumen-main.jpg (shimmer + reverb on), lumen-advanced.jpg (every parameter shown), and
// lumen-live.jpg / lumen-live-reverb.jpg (a drum loop played through, live spectrum) and
// lumen-live-levels.jpg (the same with the live levels on the time axis).
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"

static void set (LumenProcessor& p, const char* id, float plain)
{
    auto* param = p.apvts.getParameter (id);
    param->setValueNotifyingHost (param->convertTo0to1 (plain));
}

static void save (juce::Component& c, const juce::File& file)
{
    auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 2.0f);
    file.deleteFile();
    juce::FileOutputStream os (file);
    juce::JPEGImageFormat f; f.setQuality (0.9f); f.writeImageToStream (img, os);
    std::printf ("wrote %s (%d x %d)\n", file.getFullPathName().toRawUTF8(), img.getWidth(), img.getHeight());
}

// Plays a simple drum pattern (kick, snare, hats, a chord stab) for `playSeconds`, then silence
// until `totalSeconds`, feeding the live graph block by block as a host would.
static void playDrums (LumenProcessor& proc, Display& display, double playSeconds, double totalSeconds)
{
    constexpr double sr = 48000.0;
    constexpr int block = 512;
    juce::AudioBuffer<float> buffer (2, block);
    juce::MidiBuffer midi;
    juce::Random rng (3);
    const auto beat = sr * 60.0 / 110.0;
    for (juce::int64 pos = 0; pos < (juce::int64) (totalSeconds * sr); pos += block)
    {
        for (int i = 0; i < block; ++i)
        {
            const auto n = pos + i;
            float x = 0.0f;
            if (n < (juce::int64) (playSeconds * sr))
            {
                const auto inBeat = std::fmod ((double) n, beat);
                const auto beatIndex = (juce::int64) ((double) n / beat);
                const auto t = inBeat / sr;
                if (beatIndex % 2 == 0)   // kick
                    x += 0.8f * (float) (std::sin (2.0 * juce::MathConstants<double>::pi * (55.0 + 90.0 * std::exp (-t * 30.0)) * t) * std::exp (-t * 9.0));
                else                      // snare
                    x += (float) ((rng.nextFloat() * 2.0f - 1.0f) * 0.5 * std::exp (-t * 22.0)
                                  + 0.3 * std::sin (2.0 * juce::MathConstants<double>::pi * 190.0 * t) * std::exp (-t * 18.0));
                const auto th = std::fmod ((double) n, beat * 0.5) / sr;   // hats
                x += (rng.nextFloat() * 2.0f - 1.0f) * 0.12f * (float) std::exp (-th * 60.0);
            }
            buffer.setSample (0, i, x);
            buffer.setSample (1, i, x);
        }
        proc.processBlock (buffer, midi);
        display.advanceLive (block / sr);
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File outDir (argc > 1 ? juce::String (argv[1]) : juce::File::getCurrentWorkingDirectory().getFullPathName());
    outDir.createDirectory();

    for (const bool advanced : { false, true })
    {
        std::unique_ptr<LumenProcessor> proc (dynamic_cast<LumenProcessor*> (createPluginFilter()));
        using namespace ParamID;
        set (*proc, shimOn, 1.0f);   set (*proc, shimPitchA, 12.0f); set (*proc, shimPitchB, 7.0f);
        set (*proc, shimFeedback, 55.0f); set (*proc, shimDecay, 9.0f);
        set (*proc, revOn, 1.0f);    set (*proc, revDecay, 3.2f);    set (*proc, revLevel, -4.0f);
        set (*proc, delayOn, 1.0f);  set (*proc, delayFeedback, 30.0f); set (*proc, delayLevel, -8.0f);
        set (*proc, mix, 40.0f);
        proc->apvts.state.setProperty ("advancedView", advanced, nullptr);
        proc->setPlayConfigDetails (2, 2, 48000.0, 512);
        proc->prepareToPlay (48000.0, 512);

        std::unique_ptr<juce::AudioProcessorEditor> editor (proc->createEditor());
        editor->setSize (LumenView::designWidth, LumenView::designHeight);
        if (auto* view = dynamic_cast<LumenView*> (editor->getChildComponent (0)))
            view->poll();

        auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f);
        auto file = outDir.getChildFile (advanced ? "lumen-advanced.jpg" : "lumen-main.jpg");
        file.deleteFile();
        juce::FileOutputStream os (file);
        juce::JPEGImageFormat f; f.setQuality (0.9f); f.writeImageToStream (img, os);
        std::printf ("wrote %s (%d x %d)\n", file.getFullPathName().toRawUTF8(), img.getWidth(), img.getHeight());
        editor.reset();
    }

    // The live graph while audio plays: the full sound, then reverb alone.
    for (const int shot : { 0, 1, 2 })
    {
        const bool reverbOnly = shot > 0;
        std::unique_ptr<LumenProcessor> proc (dynamic_cast<LumenProcessor*> (createPluginFilter()));
        using namespace ParamID;
        if (! reverbOnly)
        {
            set (*proc, shimOn, 1.0f);   set (*proc, shimPitchA, 12.0f); set (*proc, shimPitchB, 7.0f);
            set (*proc, shimFeedback, 55.0f); set (*proc, shimDecay, 9.0f);
            set (*proc, delayOn, 1.0f);  set (*proc, delayFeedback, 30.0f); set (*proc, delayLevel, -8.0f);
        }
        set (*proc, revOn, 1.0f);    set (*proc, revDecay, reverbOnly ? 2.4f : 3.2f); set (*proc, revLevel, -4.0f);
        set (*proc, mix, 40.0f);
        proc->setPlayConfigDetails (2, 2, 48000.0, 512);
        proc->prepareToPlay (48000.0, 512);

        std::unique_ptr<juce::AudioProcessorEditor> editor (proc->createEditor());
        editor->setSize (LumenView::designWidth, LumenView::designHeight);
        auto* view = dynamic_cast<LumenView*> (editor->getChildComponent (0));
        view->poll();
        for (auto* c : view->getChildren())   // the activation prompt would cover the display
            if (dynamic_cast<rba::ActivationPanel*> (c) != nullptr)
                c->setVisible (false);
        if (shot == 2)
            view->getDisplay().setLiveStyle (Display::LiveStyle::levels);
        if (reverbOnly) playDrums (*proc, view->getDisplay(), shot == 1 ? 2.6 : 1.7, 2.6);
        else            playDrums (*proc, view->getDisplay(), 7.5, 7.5);
        save (*editor, outDir.getChildFile (shot == 0 ? "lumen-live.jpg" : shot == 1 ? "lumen-live-reverb.jpg" : "lumen-live-levels.jpg"));
        editor.reset();
    }
    return 0;
}
