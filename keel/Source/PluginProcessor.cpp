#include "PluginProcessor.h"
#include "PluginEditor.h"

KeelProcessor::KeelProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    auto raw = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    rolePar = raw (ParamID::role);           pairPar = raw (ParamID::pair);
    delta = raw (ParamID::delta);            balance = raw (ParamID::balance);
    kickLevel = raw (ParamID::kickLevel);    bassLevel = raw (ParamID::bassLevel);
    subOwner = raw (ParamID::subOwner);      crossover = raw (ParamID::crossover);
    subDepth = raw (ParamID::subDepth);      carve = raw (ParamID::carve);
    punch = raw (ParamID::punch);            bassInvert = raw (ParamID::bassInvert);
    monoBelow = raw (ParamID::monoBelow);

    // Carve depth on the bass, shown in the host's own mixer, kept out of the saved state.
    addParameter (hostGrMeter = new rba::GainReductionMeter());
    startTimerHz (30);
}

bool KeelProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void KeelProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    hostBypass.prepare (sampleRate, samplesPerBlock, juce::jmax (1, getMainBusNumOutputChannels()));
    engine.prepare (sampleRate, samplesPerBlock, getMainBusNumOutputChannels());
    setLatencySamples (engine.latencySamples());
    dryBuffer.setSize (juce::jmax (1, getMainBusNumOutputChannels()), samplesPerBlock);
    gapPeriod = juce::roundToInt (sampleRate * 40.0);
    gapLength = juce::roundToInt (sampleRate * 1.5);
    evaluationClock = 0;
}

void KeelProcessor::handleAsyncUpdate()
{
    // A fresh instance on a track called "Kick", "Bass", "808"... picks its role by itself.
    if (stateLoaded || autoRoleDone || trackName.isEmpty())
        return;
    autoRoleDone = true;
    const auto name = trackName.toLowerCase();
    int wanted = -1;
    for (auto* w : { "bass", "808", "sub", "bajo", "basse" })
        if (name.contains (w)) wanted = KeelLink::bass;
    for (auto* w : { "kick", "bassdrum", "bass drum", "kik" })
        if (name.contains (w)) wanted = KeelLink::kick;   // "bass drum" is a kick
    if (wanted < 0 || wanted == role())
        return;
    if (auto* p = apvts.getParameter (ParamID::role))
        p->setValueNotifyingHost (p->convertTo0to1 ((float) wanted));
}

void KeelProcessor::updateTrackProperties (const TrackProperties& props)
{
    trackName = props.name;
    triggerAsyncUpdate();
}

int KeelProcessor::role() const { return juce::jlimit (0, 1, juce::roundToInt (rolePar->load())); }
int KeelProcessor::pair() const { return 1 + juce::jlimit (0, KeelLink::numPairs - 1, juce::roundToInt (pairPar->load())); }

KeelEngine::Params KeelProcessor::currentParams() const
{
    KeelEngine::Params p;
    p.role = role();
    p.pair = pair();
    p.delta = delta->load() > 0.5f;
    p.balance = balance->load();
    p.kickDb = kickLevel->load();
    p.bassDb = bassLevel->load();
    p.subOwner = juce::jlimit (0, 2, juce::roundToInt (subOwner->load()));
    p.crossoverHz = crossover->load();
    p.subDepthDb = subDepth->load();
    p.carve = carve->load() / 100.0f;
    p.punch = punch->load() / 100.0f;
    p.bassInvert = bassInvert->load() > 0.5f;
    p.monoHz = monoBelow->load();
    return p;
}

void KeelProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    auto main = getBusBuffer (buffer, false, 0);
    const int numSamples = main.getNumSamples();
    for (int ch = getMainBusNumInputChannels(); ch < main.getNumChannels(); ++ch)
        main.clear (ch, 0, numSamples);
    rba::HostBypass::sanitize (buffer);   // NaN / Inf from upstream (side-chain included) never reach the DSP
    hostBypass.begin (main, getMainBusNumInputChannels());

    // The host timeline: the link matches the kick and the bass sample by sample on it.
    juce::int64 timeline = 0;
    bool playing = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto t = pos->getTimeInSamples())
            {
                timeline = *t;
                playing = pos->getIsPlaying();
            }

    const bool unlicensed = RBA_EVALUATION_GAPS && licence->grant() != expectedGrant;
    if (unlicensed)
    {
        dryBuffer.setSize (main.getNumChannels(), numSamples, false, false, true);
        for (int ch = 0; ch < main.getNumChannels(); ++ch)
            dryBuffer.copyFrom (ch, 0, main, ch, 0, numSamples);
    }

    const auto params = currentParams();
    engine.process (main, timeline, playing, params);
    hostGrMeter->setGainReductionDb (params.role == KeelLink::bass ? engine.currentCutDb() : 0.0f);

    if (unlicensed)
        applyEvaluationGaps (main, numSamples);
    guard->noteBlock (numSamples, getSampleRate(), unlicensed, RBA_EVALUATION_GAPS);
    guard->process (main, guardVoice);
    hostBypass.end (main, getLatencySamples(), hostBypassed);
}

//==============================================================================
// Pair sync: the shared settings follow whichever instance of the pair was changed last.
// Changes made here go to the pair; changes made on the partner arrive here without a change
// gesture, so they are neither an undo step nor automation written on this track.
void KeelProcessor::timerCallback() { syncPair(); }

void KeelProcessor::publishShared (KeelLink::PairState& ps, const std::array<float, 10>& values)
{
    for (size_t i = 0; i < values.size(); ++i)
        ps.values[i].store (values[i]);
    seenVersion = KeelLink::nextVersion();
    ps.version.store (seenVersion);
    lastSynced = values;
}

void KeelProcessor::syncPair()
{
    const int p = pair();
    auto* ps = KeelLink::pairState (p);
    if (ps == nullptr || ! engine.link().valid())
        return;

    const auto& ids = sharedParamIDs();
    std::array<float, 10> current {};
    for (size_t i = 0; i < ids.size(); ++i)
        current[i] = apvts.getRawParameterValue (ids[i])->load();

    if (p != syncedPair)
    {
        syncedPair = p;
        joined = false;
    }

    const auto version = ps->version.load();
    auto adopt = [&]
    {
        for (size_t i = 0; i < ids.size(); ++i)
        {
            const float v = ps->values[i].load();
            if (std::abs (v - current[i]) > 1.0e-4f)
                if (auto* param = apvts.getParameter (ids[i]))
                    param->setValueNotifyingHost (param->convertTo0to1 (v));
            lastSynced[i] = v;
        }
        seenVersion = version;
    };

    if (! joined)
    {
        // Joining a pair that is already playing: take its settings. Alone: bring mine.
        joined = true;
        if (version > 0 && engine.link().othersInPair (p) > 0) adopt();
        else publishShared (*ps, current);
        return;
    }

    bool changedHere = false;
    for (size_t i = 0; i < ids.size(); ++i)
        changedHere = changedHere || std::abs (current[i] - lastSynced[i]) > 1.0e-4f;

    if (changedHere)            publishShared (*ps, current);
    else if (version != seenVersion) adopt();
}

//==============================================================================
KeelProcessor::SumReadout KeelProcessor::readSum (std::vector<float>* kickOut, std::vector<float>* bassOut, int spectrumSize)
{
    SumReadout r;
    auto& link = engine.link();
    const int p = pair();
    if (! link.valid())
        return r;

    // The newest timeline position every member of the pair has written.
    juce::int64 end = std::numeric_limits<juce::int64>::max();
    int kicks = 0, basses = 0;
    for (int role : { (int) KeelLink::kick, (int) KeelLink::bass })
    {
        const int n = link.forEachInPair (p, role, [&] (const KeelLink::Slot& s) { end = juce::jmin (end, s.lastOutputPos.load()); });
        (role == KeelLink::kick ? kicks : basses) = n;
    }
    if (kicks == 0 || basses == 0 || end < 0)
        return r;

    constexpr int window = 4096, warmup = 2048;
    const int total = juce::jmax (window + warmup, spectrumSize);
    std::vector<float> k ((size_t) total, 0.0f), b ((size_t) total, 0.0f);
    const auto start = end - total + 1;
    link.forEachInPair (p, KeelLink::kick, [&] (const KeelLink::Slot& s) { for (int i = 0; i < total; ++i) k[(size_t) i] += s.output.read (start + i); });
    link.forEachInPair (p, KeelLink::bass, [&] (const KeelLink::Slot& s) { for (int i = 0; i < total; ++i) b[(size_t) i] += s.output.read (start + i); });

    // Low band (< 120 Hz) for the phase check: 4th-order low-pass, warmed up before the window.
    const double fs = juce::jmax (1.0, getSampleRate());
    auto lowPass = [fs] (std::vector<float>& x, int from)
    {
        const double w = 2.0 * juce::MathConstants<double>::pi * 120.0 / fs, c = std::cos (w), a = std::sin (w) / (2.0 * 0.7071), n = 1.0 / (1.0 + a);
        const double b0 = (1.0 - c) * 0.5 * n, b1 = (1.0 - c) * n, a1 = -2.0 * c * n, a2 = (1.0 - a) * n;
        std::vector<float> y (x.size() - (size_t) from);
        for (int pass = 0; pass < 2; ++pass)
        {
            double z1 = 0, z2 = 0;
            for (size_t i = 0; i < y.size(); ++i)
            {
                const double in = pass == 0 ? x[(size_t) from + i] : y[i];
                const double out = b0 * in + z1;
                z1 = b1 * in - a1 * out + z2;
                z2 = b0 * in - a2 * out;
                y[i] = (float) out;
            }
        }
        return y;
    };
    const int from = total - window - warmup;
    const auto kl = lowPass (k, from), bl = lowPass (b, from);

    double peak = 0, kk = 0, bb = 0, xy = 0, xx = 0, yy = 0;
    for (int i = total - window; i < total; ++i)
    {
        const double kv = k[(size_t) i], bv = b[(size_t) i];
        peak = juce::jmax (peak, std::abs (kv + bv));
        kk += kv * kv; bb += bv * bv;
        const auto j = (size_t) (i - from);
        xy += (double) kl[j] * bl[j]; xx += (double) kl[j] * kl[j]; yy += (double) bl[j] * bl[j];
    }
    r.valid = true;
    r.sumPeakDb = (float) juce::Decibels::gainToDecibels (peak, -120.0);
    r.kickRmsDb = (float) (10.0 * std::log10 (kk / window + 1.0e-12));
    r.bassRmsDb = (float) (10.0 * std::log10 (bb / window + 1.0e-12));
    r.subCorrelation = xx > 1.0e-9 && yy > 1.0e-9 ? (float) (xy / std::sqrt (xx * yy)) : 0.0f;

    if (spectrumSize > 0)
    {
        if (kickOut != nullptr) kickOut->assign (k.end() - spectrumSize, k.end());
        if (bassOut != nullptr) bassOut->assign (b.end() - spectrumSize, b.end());
    }
    return r;
}

//==============================================================================
const std::vector<rba::state::Migration>& KeelProcessor::stateMigrations()
{
    // One step per stateVersion bump, oldest first. Never edit a released step.
    static const std::vector<rba::state::Migration> steps {};
    return steps;
}

void KeelProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    rba::state::save (apvts, stateVersion, destData);
}

void KeelProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (rba::state::load (apvts, data, sizeInBytes, stateVersion, stateMigrations()))
        stateLoaded = true;
}

void KeelProcessor::applyEvaluationGaps (juce::AudioBuffer<float>& buffer, int numSamples)
{
    if (gapPeriod <= 0)
        return;
    const int numCh = juce::jmin (buffer.getNumChannels(), dryBuffer.getNumChannels());
    for (int i = 0; i < numSamples; ++i)
    {
        const auto phasePos = (evaluationClock + i) % gapPeriod;
        if (phasePos >= gapPeriod / 2 && phasePos < gapPeriod / 2 + gapLength)
            for (int ch = 0; ch < numCh; ++ch)
                buffer.setSample (ch, i, dryBuffer.getSample (ch, i));
    }
    evaluationClock += numSamples;
}

juce::AudioProcessorEditor* KeelProcessor::createEditor()
{
    return new KeelEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new KeelProcessor();
}
