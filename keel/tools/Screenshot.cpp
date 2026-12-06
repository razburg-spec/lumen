// Renders the Keel interface (bass and kick instances, linked) to image files, for previews, the
// website and layout checks, and checks the pair sync between two instances.
// Usage: KeelScreenshot <out-dir> [activate]
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <rba/ActivationPanel.h>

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

static KeelView* findView (juce::Component& c)
{
    if (auto* view = dynamic_cast<KeelView*> (&c)) return view;
    for (auto* child : c.getChildren())
        if (auto* v = findView (*child)) return v;
    return nullptr;
}

struct Transport : juce::AudioPlayHead
{
    juce::int64 position = 0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setTimeInSamples (position);
        info.setIsPlaying (true);
        return info;
    }
};

static void setParam (KeelProcessor& p, const char* id, float plain)
{
    auto* param = p.apvts.getParameter (id);
    param->beginChangeGesture();
    param->setValueNotifyingHost (param->convertTo0to1 (plain));
    param->endChangeGesture();
}

static void save (juce::Component& editor, const juce::File& dir, const juce::String& name)
{
    for (float scale : { 1.0f, 2.0f })
    {
        auto img = editor.createComponentSnapshot (editor.getLocalBounds(), true, scale);
        const auto file = dir.getChildFile (name + (scale > 1.0f ? "-2x.png" : ".png"));
        file.deleteFile();
        juce::FileOutputStream os (file);
        juce::PNGImageFormat().writeImageToStream (img, os);
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File outDir (argc > 1 ? juce::String (argv[1]) : juce::File::getCurrentWorkingDirectory().getFullPathName());
    outDir.createDirectory();
    keepActivation = argc > 2 && juce::String (argv[2]) == "activate";
    int failures = 0;

    const double sr = 48000.0;
    const int block = 512;
    Transport transport;
    std::unique_ptr<KeelProcessor> kick (dynamic_cast<KeelProcessor*> (createPluginFilter()));
    std::unique_ptr<KeelProcessor> bass (dynamic_cast<KeelProcessor*> (createPluginFilter()));
    for (auto* p : { kick.get(), bass.get() })
    {
        p->setPlayConfigDetails (2, 2, sr, block);
        p->prepareToPlay (sr, block);
        p->setPlayHead (&transport);
    }

    // A fresh instance on a track named "Bass" takes the bass role by itself.
    juce::AudioProcessor::TrackProperties props;
    props.name = juce::String ("Bass DI");
    bass->updateTrackProperties (props);
    bass->applyPendingTrackName();
    std::printf ("auto role from track name: %s\n", bass->role() == KeelLink::bass ? "ok" : "FAILED");
    failures += bass->role() == KeelLink::bass ? 0 : 1;

    std::unique_ptr<juce::AudioProcessorEditor> kickEditor (kick->createEditor()), bassEditor (bass->createEditor());
    kickEditor->setSize (KeelView::designWidth, KeelView::designHeight);
    bassEditor->setSize (KeelView::designWidth, KeelView::designHeight);

    // Kick every 0.5 s (pitch drop to 52 Hz), bass line around 55 Hz with harmonics.
    juce::AudioBuffer<float> kb (2, block), bb (2, block);
    juce::MidiBuffer midi;
    juce::int64 n = 0;
    double kickPhase = 0.0, bassPhase = 0.0;
    const double twoPi = 2.0 * juce::MathConstants<double>::pi;
    const double notes[] = { 55.0, 55.0, 65.4, 49.0 };
    auto run = [&] (int blocks)
    {
        for (int b = 0; b < blocks; ++b)
        {
            for (int i = 0; i < block; ++i, ++n)
            {
                const double t = (double) n / sr;
                const double tk = std::fmod (t, 0.5);
                if (tk < 1.0 / sr) kickPhase = 0.0;
                const double fk = 52.0 + 58.0 * std::exp (-tk / 0.03);
                kickPhase += fk / sr;
                const float kv = (float) (0.8 * std::sin (twoPi * kickPhase) * std::exp (-tk / 0.12));
                const double fb = notes[(int) std::fmod (t, 4.0)];
                bassPhase += fb / sr; bassPhase -= std::floor (bassPhase);
                const float bv = (float) (0.4 * std::sin (twoPi * bassPhase) + 0.15 * std::sin (2.0 * twoPi * bassPhase) + 0.06 * std::sin (3.0 * twoPi * bassPhase));
                kb.setSample (0, i, kv); kb.setSample (1, i, kv);
                bb.setSample (0, i, bv); bb.setSample (1, i, bv);
            }
            kick->processBlock (kb, midi);
            bass->processBlock (bb, midi);
            transport.position += block;
            if (b % 4 == 0)
            {
                if (auto* v = findView (*kickEditor)) v->poll();
                if (auto* v = findView (*bassEditor)) v->poll();
            }
        }
    };

    run (20);
    kick->syncPair();
    bass->syncPair();

    // Pair sync: a knob moved on the kick moves on the bass, and the other way round.
    setParam (*kick, ParamID::carve, 70.0f);
    setParam (*kick, ParamID::subOwner, 0.0f);
    kick->syncPair();
    bass->syncPair();
    const bool kickToBass = std::abs (bass->apvts.getRawParameterValue (ParamID::carve)->load() - 70.0f) < 0.01f
                            && juce::roundToInt (bass->apvts.getRawParameterValue (ParamID::subOwner)->load()) == 0;
    setParam (*bass, ParamID::punch, 65.0f);
    bass->syncPair();
    kick->syncPair();
    const bool bassToKick = std::abs (kick->apvts.getRawParameterValue (ParamID::punch)->load() - 65.0f) < 0.01f;
    // Role and pair stay local.
    const bool rolesKept = kick->role() == KeelLink::kick && bass->role() == KeelLink::bass;
    std::printf ("pair sync kick -> bass: %s\npair sync bass -> kick: %s\nroles stay local: %s\n",
                 kickToBass ? "ok" : "FAILED", bassToKick ? "ok" : "FAILED", rolesKept ? "ok" : "FAILED");
    failures += (kickToBass ? 0 : 1) + (bassToKick ? 0 : 1) + (rolesKept ? 0 : 1);
    // The partner's change is not an undo step on this track.
    std::printf ("partner change not in this track's undo: %s\n", bass->history.numUndoSteps() == 1 ? "ok" : "FAILED");
    failures += bass->history.numUndoSteps() == 1 ? 0 : 1;

    run (300);
    std::printf ("linked: kick %s, bass %s; bass carve now %.1f dB\n", kick->getEngine().isLinked() ? "yes" : "no",
                 bass->getEngine().isLinked() ? "yes" : "no", bass->getEngine().currentCutDb());
    failures += kick->getEngine().isLinked() && bass->getEngine().isLinked() ? 0 : 1;
    const auto sum = bass->readSum();
    std::printf ("sum: valid %d  peak %.1f dBFS  kick-bass %.1f dB  sub corr %.2f\n", (int) sum.valid, sum.sumPeakDb,
                 sum.kickRmsDb - sum.bassRmsDb, sum.subCorrelation);
    failures += sum.valid ? 0 : 1;

    // Stop at a moment the kick sounds, so the screen shows the carve.
    while (std::fmod ((double) (n - bass->getLatencySamples()) / sr, 0.5) > 0.03 || std::fmod ((double) (n - bass->getLatencySamples()) / sr, 0.5) < 0.012)
        run (1);
    for (auto* e : { kickEditor.get(), bassEditor.get() })
        if (auto* v = findView (*e)) { for (int i = 0; i < 3; ++i) v->poll(); }

    hideOverlays (*kickEditor);
    hideOverlays (*bassEditor);
    if (auto layout = juce::SystemStats::getEnvironmentVariable ("KEEL_LAYOUT_JSON", {}); layout.isNotEmpty())
        if (auto* view = findView (*bassEditor))
            juce::File (layout).replaceWithText (view->layoutJson());
    save (*bassEditor, outDir, "keel-bass");
    save (*kickEditor, outDir, "keel-kick");

    // State round trip.
    juce::MemoryBlock state;
    bass->getStateInformation (state);
    std::unique_ptr<KeelProcessor> copy (dynamic_cast<KeelProcessor*> (createPluginFilter()));
    copy->setStateInformation (state.getData(), (int) state.getSize());
    const bool same = copy->role() == KeelLink::bass && std::abs (copy->apvts.getRawParameterValue (ParamID::carve)->load() - 70.0f) < 0.01f;
    std::printf ("state round trip: %s\n", same ? "ok" : "FAILED");
    failures += same ? 0 : 1;

    kickEditor.reset();
    bassEditor.reset();
    std::printf ("%s\n", failures == 0 ? "ALL OK" : "FAILURES");
    return failures == 0 ? 0 : 1;
}
