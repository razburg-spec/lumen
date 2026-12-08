// RBA QA host: loads one VST3 and runs a single named test, printing one JSON line.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <chrono>
#include <cmath>

using namespace juce;

static std::unique_ptr<AudioPluginInstance> loadPlugin (const String& path, double sr, int block)
{
    static AudioPluginFormatManager fm;
    static bool init = false;
    if (! init) { fm.addFormat (new VST3PluginFormat()); init = true; }
    OwnedArray<PluginDescription> types;
    VST3PluginFormat vst3;
    vst3.findAllTypesForFile (types, path);
    if (types.isEmpty()) return nullptr;
    String err;
    auto inst = fm.createPluginInstance (*types[0], sr, block, err);
    if (inst == nullptr) std::fprintf (stderr, "load error: %s\n", err.toRawUTF8());
    return inst;
}

static AudioChannelSet layoutFor (const String& name)
{
    if (name == "mono") return AudioChannelSet::mono();
    if (name == "stereo") return AudioChannelSet::stereo();
    if (name == "5.1") return AudioChannelSet::create5point1();
    if (name == "7.1") return AudioChannelSet::create7point1();
    if (name == "7.1.4") return AudioChannelSet::create7point1point4();
    if (name == "9.1.6") return AudioChannelSet::create9point1point6();
    return AudioChannelSet::stereo();
}

static bool applyLayout (AudioPluginInstance& p, const String& name)
{
    auto set = layoutFor (name);
    auto layout = p.getBusesLayout();
    if (layout.inputBuses.size() > 0) layout.inputBuses.getReference (0) = set;
    if (layout.outputBuses.size() > 0) layout.outputBuses.getReference (0) = set;
    if (! p.checkBusesLayoutSupported (layout)) return false;
    return p.setBusesLayout (layout);
}

struct Gen
{
    Random rng { 1234 };
    double ph1 = 0, ph2 = 0, sr = 48000;
    float pinkState = 0;
    float next()
    {
        ph1 += 2 * MathConstants<double>::pi * 110.0 / sr;
        ph2 += 2 * MathConstants<double>::pi * 3150.0 / sr;
        pinkState = 0.97f * pinkState + 0.03f * (rng.nextFloat() * 2 - 1);
        return 0.15f * (float) std::sin (ph1) + 0.05f * (float) std::sin (ph2) + 0.4f * pinkState;
    }
};

static Array<AudioProcessorParameter*> userParams (AudioPluginInstance& p)
{
    Array<AudioProcessorParameter*> r;
    auto* byp = p.getBypassParameter();
    for (auto* q : p.getParameters())
        if (q != byp && q->isAutomatable() && ! q->isMetaParameter())
            r.add (q);
    return r;
}

static void setDefaults (AudioPluginInstance& p)
{
    for (auto* q : userParams (p)) q->setValue (q->getDefaultValue());
}

static void setRandom (AudioPluginInstance& p, int seed)
{
    Random r (seed);
    for (auto* q : userParams (p)) q->setValue (r.nextFloat());
}

struct Stats
{
    int64 nonFinite = 0, subnormal = 0, samples = 0;
    float peak = 0;
    double procSec = 0;
    int64 firstNonFinite = -1;
    float tailPeak = 0; // peak over the last quarter
};

// Renders `seconds` of input through p. blockFn returns the size of the next block.
template <typename BlockFn, typename InFn>
static Stats render (AudioPluginInstance& p, double seconds, int maxBlock, BlockFn blockFn, InFn inFn,
                     std::vector<float>* capture = nullptr, bool bypassed = false)
{
    Stats s;
    const int nch = jmax (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
    const int mainIn = p.getMainBusNumInputChannels();
    const int mainOut = p.getMainBusNumOutputChannels();
    const int64 total = (int64) (seconds * p.getSampleRate());
    AudioBuffer<float> buf (nch, jmax (maxBlock, 4096) * 2 + 8);
    MidiBuffer midi;
    int64 pos = 0;
    while (pos < total)
    {
        int n = (int) jmin<int64> (blockFn(), total - pos);
        if (n <= 0) n = 1;
        buf.setSize (nch, n, false, false, true);
        buf.clear();
        for (int i = 0; i < n; ++i)
        {
            const float x = inFn (pos + i);
            for (int ch = 0; ch < mainIn; ++ch) buf.setSample (ch, i, x * (ch % 2 == 0 ? 1.0f : 0.9f));
        }
        auto t0 = std::chrono::steady_clock::now();
        if (bypassed) p.processBlockBypassed (buf, midi); else p.processBlock (buf, midi);
        s.procSec += std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        for (int ch = 0; ch < mainOut; ++ch)
        {
            auto* d = buf.getReadPointer (ch);
            for (int i = 0; i < n; ++i)
            {
                const float v = d[i];
                if (! std::isfinite (v)) { if (s.firstNonFinite < 0) s.firstNonFinite = pos + i; ++s.nonFinite; continue; }
                if (v != 0.0f && std::fpclassify (v) == FP_SUBNORMAL) ++s.subnormal;
                s.peak = jmax (s.peak, std::abs (v));
                if (pos + i > total * 3 / 4) s.tailPeak = jmax (s.tailPeak, std::abs (v));
            }
        }
        if (capture != nullptr)
            for (int i = 0; i < n; ++i) capture->push_back (mainOut > 0 ? buf.getSample (0, i) : 0.0f);
        pos += n;
        s.samples += n;
    }
    return s;
}

static String statsJson (const Stats& s, double seconds)
{
    return "\"nonFinite\":" + String (s.nonFinite) + ",\"firstNonFinite\":" + String (s.firstNonFinite)
         + ",\"subnormal\":" + String (s.subnormal) + ",\"peakDb\":" + String (Decibels::gainToDecibels (s.peak, -200.0f), 2)
         + ",\"tailPeakDb\":" + String (Decibels::gainToDecibels (s.tailPeak, -200.0f), 2)
         + ",\"rtFactor\":" + String (s.procSec / seconds, 5);
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI gui;
    if (argc < 3) { std::puts ("usage: RbaQaHost plugin.vst3 test args..."); return 2; }
    const String path = argv[1], test = argv[2];
    StringArray a; for (int i = 3; i < argc; ++i) a.add (argv[i]);
    auto arg = [&] (int i, const String& d) { return i < a.size() ? a[i] : d; };

    const double sr = arg (0, "48000").getDoubleValue();
    const String layout = arg (1, "stereo");
    String out = "{\"test\":\"" + test + "\",\"sr\":" + String (sr) + ",\"layout\":\"" + layout + "\"";

    if (test == "info")
    {
        auto p = loadPlugin (path, 48000, 512);
        if (! p) { std::puts ("{\"error\":\"load\"}"); return 1; }
        String lays;
        for (auto l : { "mono", "stereo", "5.1", "7.1", "7.1.4", "9.1.6" })
            if (applyLayout (*p, l)) lays << l << ",";
        applyLayout (*p, "stereo");
        p->prepareToPlay (48000, 512);
        out << ",\"name\":\"" << p->getName() << "\",\"params\":" << userParams (*p).size()
            << ",\"layouts\":\"" << lays << "\",\"latency\":" << p->getLatencySamples()
            << ",\"tail\":" << p->getTailLengthSeconds() << ",\"buses_in\":" << p->getBusCount (true) << "}";
        std::puts (out.toRawUTF8());
        p->releaseResources();
        return 0;
    }

    if (test == "render")
    {
        // args: sr layout block mode prepBlock seconds
        const String blockS = arg (2, "512"), mode = arg (3, "default");
        int prep = arg (4, "0").getIntValue();
        const double secs = arg (5, "0.5").getDoubleValue();
        const bool var = blockS == "var";
        const int block = var ? 4096 : blockS.getIntValue();
        if (prep <= 0) prep = block;
        auto p = loadPlugin (path, sr, prep);
        if (! p) { std::puts ("{\"error\":\"load\"}"); return 1; }
        if (! applyLayout (*p, layout)) { std::puts ((out + ",\"skip\":\"layout\"}").toRawUTF8()); return 0; }
        if (mode.startsWith ("random")) setRandom (*p, mode.fromFirstOccurrenceOf (":", false, false).getIntValue());
        else setDefaults (*p);
        p->prepareToPlay (sr, prep);
        Random r (99);
        Gen g; g.sr = sr;
        auto s = render (*p, secs, block, [&] { return var ? 1 + r.nextInt (4096) : block; }, [&] (int64) { return g.next(); });
        out << ",\"block\":\"" << blockS << "\",\"prep\":" << prep << ",\"mode\":\"" << mode << "\"," << statsJson (s, secs) << "}";
        std::puts (out.toRawUTF8());
        p->releaseResources();
        return 0;
    }

    if (test == "nan")
    {
        // args: sr layout kind(nan|inf) mode
        const String kind = arg (2, "nan"), mode = arg (3, "default");
        auto p = loadPlugin (path, sr, 512);
        if (! p || ! applyLayout (*p, layout)) { std::puts ("{\"error\":\"load\"}"); return 1; }
        if (mode.startsWith ("random")) setRandom (*p, mode.fromFirstOccurrenceOf (":", false, false).getIntValue()); else setDefaults (*p);
        p->prepareToPlay (sr, 512);
        Gen g; g.sr = sr;
        const float bad = kind == "inf" ? std::numeric_limits<float>::infinity() : std::numeric_limits<float>::quiet_NaN();
        const int64 at = (int64) (0.2 * sr);
        std::vector<float> cap;
        auto s = render (*p, 4.0, 512, [] { return 512; }, [&] (int64 i) { return i == at ? bad : g.next(); }, &cap);
        // Is the output still non-finite in the last second?
        int64 lastBad = 0; const int64 lastSec = (int64) cap.size() - (int64) sr;
        for (int64 i = lastSec; i < (int64) cap.size(); ++i) if (! std::isfinite (cap[(size_t) i])) ++lastBad;
        float lastPeak = 0; for (int64 i = lastSec; i < (int64) cap.size(); ++i) if (std::isfinite (cap[(size_t) i])) lastPeak = jmax (lastPeak, std::abs (cap[(size_t) i]));
        out << ",\"kind\":\"" << kind << "\",\"mode\":\"" << mode << "\",\"badInLastSecond\":" << String (lastBad)
            << ",\"lastSecondPeakDb\":" << String (Decibels::gainToDecibels (lastPeak, -200.0f), 2) << "," << statsJson (s, 4.0) << "}";
        std::puts (out.toRawUTF8());
        p->releaseResources();
        return 0;
    }

    if (test == "latency")
    {
        // Reported latency vs. measured (cross-correlation), normal and bypassed, at defaults.
        auto p = loadPlugin (path, sr, 512);
        if (! p || ! applyLayout (*p, layout)) { std::puts ("{\"error\":\"load\"}"); return 1; }
        setDefaults (*p);
        p->prepareToPlay (sr, 512);
        const int rep = p->getLatencySamples();
        Random nr (7);
        std::vector<float> in;
        const int64 N = (int64) (1.0 * sr);
        for (int64 i = 0; i < N; ++i) in.push_back (nr.nextFloat() * 0.5f - 0.25f);
        auto measure = [&] (bool byp, int& lagOut, double& corrOut, double& nullDb)
        {
            p->reset();
            std::vector<float> cap;
            render (*p, 1.0, 512, [] { return 512; }, [&] (int64 i) { return in[(size_t) i]; }, &cap, byp);
            int best = 0; double bestC = -1;
            const int maxLag = jmin (65536, (int) N / 2);
            const int64 from = N / 4, to = N - maxLag > from ? N - maxLag : N / 2;
            double ein = 0; for (int64 i = from; i < to; ++i) ein += (double) in[(size_t) i] * in[(size_t) i];
            for (int lag = 0; lag < maxLag; ++lag)
            {
                double c = 0, e = 0;
                for (int64 i = from; i < to; i += 4) { c += (double) in[(size_t) i] * cap[(size_t) (i + lag)]; e += (double) cap[(size_t) (i + lag)] * cap[(size_t) (i + lag)]; }
                const double nc = c / std::sqrt (jmax (1e-20, e * ein / 4));
                if (nc > bestC) { bestC = nc; best = lag; }
            }
            lagOut = best; corrOut = bestC;
            double err = 0, sig = 0;
            for (int64 i = from; i < to; ++i) { const double d = cap[(size_t) (i + rep)] - in[(size_t) i]; err += d * d; sig += (double) in[(size_t) i] * in[(size_t) i]; }
            nullDb = 10 * std::log10 (jmax (1e-30, err / sig));
        };
        int lagN, lagB; double cN, cB, nN, nB;
        measure (false, lagN, cN, nN);
        measure (true, lagB, cB, nB);
        out << ",\"reported\":" << rep << ",\"measured\":" << lagN << ",\"corr\":" << String (cN, 3) << ",\"nullVsDelayedInputDb\":" << String (nN, 1)
            << ",\"bypassMeasured\":" << lagB << ",\"bypassCorr\":" << String (cB, 3) << ",\"bypassNullDb\":" << String (nB, 1) << "}";
        std::puts (out.toRawUTF8());
        p->releaseResources();
        return 0;
    }

    if (test == "clicks")
    {
        // For each parameter: step from default to a far value during a sine; compare the
        // 2nd-difference peak just after the change with the settled peak afterwards.
        auto p = loadPlugin (path, sr, 256);
        if (! p || ! applyLayout (*p, layout)) { std::puts ("{\"error\":\"load\"}"); return 1; }
        const String base = arg (2, "default");
        out << ",\"base\":\"" << base << "\"";
        p->prepareToPlay (sr, 256);
        String res;
        auto setBase = [&] { if (base.startsWith ("random")) setRandom (*p, base.fromFirstOccurrenceOf (":", false, false).getIntValue()); else setDefaults (*p); };
        for (auto* q : userParams (*p))
        {
            setBase();
            p->reset();
            double ph = 0;
            auto sine = [&] (int64) { ph += 2 * MathConstants<double>::pi * 220.0 / sr; return 0.25f * (float) std::sin (ph); };
            std::vector<float> cap;
            render (*p, 0.5, 256, [] { return 256; }, sine, &cap);
            const size_t change = cap.size();
            const float d = q->getValue();
            q->setValue (d < 0.5f ? jmin (1.0f, d + 0.6f) : jmax (0.0f, d - 0.6f));
            render (*p, 0.6, 256, [] { return 256; }, sine, &cap);
            auto d2peak = [&] (size_t a, size_t b) { float m = 0; for (size_t i = jmax<size_t> (a, 2); i < b && i < cap.size(); ++i) if (std::isfinite (cap[i])) m = jmax (m, std::abs (cap[i] - 2 * cap[i - 1] + cap[i - 2])); return m; };
            const size_t w = (size_t) (0.02 * sr);
            const float before = d2peak (change - (size_t) (0.2 * sr), change);
            const float spike = d2peak (change, change + w);
            const float after = d2peak (change + (size_t) (0.35 * sr), cap.size());
            const float ref = jmax (before, after, 1e-6f);
            const float ratioDb = Decibels::gainToDecibels (spike / ref, -200.0f);
            res << "{\"param\":\"" << q->getName (40).replace ("\"", "'") << "\",\"steps\":" << q->getNumSteps()
                << ",\"clickDb\":" << String (ratioDb, 1) << "},";
        }
        out << ",\"results\":[" << res.dropLastCharacters (1) << "]}";
        std::puts (out.toRawUTF8());
        p->releaseResources();
        return 0;
    }

    if (test == "denormal")
    {
        // 0.5 s signal then 6 s silence: tail CPU vs signal CPU, subnormal output count.
        auto p = loadPlugin (path, sr, 512);
        if (! p || ! applyLayout (*p, layout)) { std::puts ("{\"error\":\"load\"}"); return 1; }
        const String mode = arg (2, "default");
        if (mode.startsWith ("random")) setRandom (*p, mode.fromFirstOccurrenceOf (":", false, false).getIntValue()); else setDefaults (*p);
        p->prepareToPlay (sr, 512);
        Gen g; g.sr = sr;
        auto sig = render (*p, 1.0, 512, [] { return 512; }, [&] (int64) { return g.next(); });
        auto sil = render (*p, 6.0, 512, [] { return 512; }, [] (int64) { return 0.0f; });
        auto sil2 = render (*p, 2.0, 512, [] { return 512; }, [] (int64) { return 0.0f; });
        out << ",\"mode\":\"" << mode << "\",\"signalRt\":" << String (sig.procSec, 5) << ",\"silenceRtPerSec\":" << String (sil.procSec / 6.0, 5)
            << ",\"lateSilenceRtPerSec\":" << String (sil2.procSec / 2.0, 5)
            << ",\"subnormalOut\":" << String (sil.subnormal + sil2.subnormal) << ",\"lateSilencePeakDb\":" << String (Decibels::gainToDecibels (sil2.peak, -200.0f), 1) << "}";
        std::puts (out.toRawUTF8());
        p->releaseResources();
        return 0;
    }

    if (test == "cpu")
    {
        // args: sr layout block mode
        const int block = arg (2, "512").getIntValue();
        const String mode = arg (3, "default");
        auto p = loadPlugin (path, sr, block);
        if (! p || ! applyLayout (*p, layout)) { std::puts ((out + ",\"skip\":\"layout\"}").toRawUTF8()); return 0; }
        if (mode.startsWith ("random")) setRandom (*p, mode.fromFirstOccurrenceOf (":", false, false).getIntValue());
        else if (mode == "max") { for (auto* q : userParams (*p)) q->setValue (1.0f); }
        else setDefaults (*p);
        p->prepareToPlay (sr, block);
        Gen g; g.sr = sr;
        render (*p, 0.5, block, [&] { return block; }, [&] (int64) { return g.next(); });
        auto s = render (*p, 4.0, block, [&] { return block; }, [&] (int64) { return g.next(); });
        out << ",\"block\":" << block << ",\"mode\":\"" << mode << "\",\"cpuPercentOfRealtime\":" << String (100.0 * s.procSec / 4.0, 2) << "}";
        std::puts (out.toRawUTF8());
        p->releaseResources();
        return 0;
    }

    if (test == "state")
    {
        // Random params -> getState -> fresh instance setState -> compare; and repeat-get stability.
        int mism = 0; String which;
        for (int seed = 1; seed <= 5; ++seed)
        {
            auto p = loadPlugin (path, sr, 512);
            auto q2 = loadPlugin (path, sr, 512);
            if (! p || ! q2) { std::puts ("{\"error\":\"load\"}"); return 1; }
            p->prepareToPlay (sr, 512); q2->prepareToPlay (sr, 512);
            setRandom (*p, seed * 31);
            MessageManager::getInstance()->runDispatchLoopUntil (300);
            Gen g; g.sr = sr;
            render (*p, 0.05, 512, [] { return 512; }, [&] (int64) { return g.next(); });
            MemoryBlock mb; p->getStateInformation (mb);
            q2->setStateInformation (mb.getData(), (int) mb.getSize());
            MessageManager::getInstance()->runDispatchLoopUntil (300);
            render (*q2, 0.05, 512, [] { return 512; }, [&] (int64) { return g.next(); });
            auto q3 = loadPlugin (path, sr, 512); q3->prepareToPlay (sr, 512);
            MemoryBlock mb2; q2->getStateInformation (mb2);
            q3->setStateInformation (mb2.getData(), (int) mb2.getSize());
            MessageManager::getInstance()->runDispatchLoopUntil (300);
            render (*q3, 0.05, 512, [] { return 512; }, [&] (int64) { return g.next(); });
            auto a1 = userParams (*p); auto a2 = userParams (*q2); auto a3 = userParams (*q3);
            for (int i = 0; i < jmin (a1.size(), a2.size()); ++i)
                if (a1[i]->getCurrentValueAsText() != a2[i]->getCurrentValueAsText()
                    || std::abs (a2[i]->getValue() - a3[i]->getValue()) > 1e-4f)
                {
                    ++mism;
                    if (! which.contains (a1[i]->getName (30))) which << a1[i]->getName (30).replace ("\"", "'") << "(" << String (a1[i]->getValue(), 4) << "->" << String (a2[i]->getValue(), 4) << "->" << String (a3[i]->getValue(), 4) << " '" << a1[i]->getCurrentValueAsText() << "'->'" << a2[i]->getCurrentValueAsText() << "' steps " << a1[i]->getNumSteps() << ");";
                }
            p->releaseResources(); q2->releaseResources(); q3->releaseResources();
        }
        out << ",\"mismatches\":" << mism << ",\"which\":\"" << which << "\"}";
        std::puts (out.toRawUTF8());
        return 0;
    }

    if (test == "loud")
    {
        // args: sr layout gainDb mode outfile [paramName=value01 ...]
        const float gdb = arg (2, "12").getFloatValue();
        const String mode = arg (3, "default"), file = arg (4, "/tmp/loud.f32");
        auto p = loadPlugin (path, sr, 512);
        if (! p || ! applyLayout (*p, layout)) { std::puts ("{\"error\":\"load\"}"); return 1; }
        if (mode.startsWith ("random")) setRandom (*p, mode.fromFirstOccurrenceOf (":", false, false).getIntValue()); else setDefaults (*p);
        for (int k = 5; k < a.size(); ++k)
            for (auto* q : userParams (*p))
                if (q->getName (60) == a[k].upToFirstOccurrenceOf ("=", false, false))
                    q->setValue (a[k].fromFirstOccurrenceOf ("=", false, false).getFloatValue());
        p->prepareToPlay (sr, 512);
        Gen g; g.sr = sr;
        const float gain = Decibels::decibelsToGain (gdb);
        Random rr (5);
        std::vector<float> cap;
        // bursts of a loud drum-like signal plus sustained tones
        auto s = render (*p, 3.0, 512, [] { return 512; }, [&] (int64 i) {
            const double t = (double) i / sr; const double ph = std::fmod (t, 0.25);
            const float kick = (float) (std::exp (-ph * 30.0) * std::sin (2 * MathConstants<double>::pi * (50 + 100 * std::exp (-ph * 40)) * ph));
            return gain * (0.6f * kick + 0.5f * g.next() + 0.2f * (rr.nextFloat() * 2 - 1) * (float) std::exp (-ph * 80.0)); }, &cap);
        FileOutputStream fo { File (file) }; fo.setPosition (0); fo.truncate();
        fo.write (cap.data(), cap.size() * sizeof (float));
        String vals; for (auto* q : userParams (*p)) vals << q->getName (30).replace ("\"", "'") << "=" << q->getCurrentValueAsText().replace ("\"", "'") << "|";
        out << ",\"gainDb\":" << gdb << ",\"mode\":\"" << mode << "\",\"latency\":" << p->getLatencySamples() << "," << statsJson (s, 3.0) << ",\"params\":\"" << vals << "\"}";
        std::puts (out.toRawUTF8());
        p->releaseResources();
        return 0;
    }

    if (test == "editor")
    {
        // args: _ _ outPng  -> opens the editor on the current X display, reports sizes, screenshots the screen
        const String png = arg (2, "/tmp/ed.png");
        auto p = loadPlugin (path, 48000, 512);
        if (! p) { std::puts ("{\"error\":\"load\"}"); return 1; }
        p->prepareToPlay (48000, 512);
        auto* d = Desktop::getInstance().getDisplays().getPrimaryDisplay();
        std::unique_ptr<AudioProcessorEditor> ed (p->createEditorIfNeeded());
        if (ed == nullptr) { std::puts ("{\"error\":\"noeditor\"}"); return 1; }
        ed->setTopLeftPosition (0, 0);
        ed->setOpaque (true);
        ed->addToDesktop (0);
        ed->setVisible (true);
        MessageManager::getInstance()->runDispatchLoopUntil (2500);
        const auto b = ed->getBounds();
        String cmd = "import -window root '" + png + "'";
        std::system (cmd.toRawUTF8());
        out << ",\"screen\":\"" << (d ? d->userArea.toString() : String()) << "\",\"scale\":" << (d ? d->scale : 0)
            << ",\"editorW\":" << b.getWidth() << ",\"editorH\":" << b.getHeight()
            << ",\"widthShare\":" << String (d ? (double) b.getWidth() / d->userArea.getWidth() : 0.0, 3)
            << ",\"heightShare\":" << String (d ? (double) b.getHeight() / d->userArea.getHeight() : 0.0, 3) << "}";
        std::puts (out.toRawUTF8());
        ed->removeFromDesktop();
        ed.reset();
        p->releaseResources();
        return 0;
    }

    std::puts ("{\"error\":\"unknown test\"}");
    return 2;
}
