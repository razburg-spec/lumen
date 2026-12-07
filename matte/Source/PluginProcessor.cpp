#include "PluginProcessor.h"
#include "PluginEditor.h"

const juce::Identifier MatteProcessor::mapTag { "LEARNMAP" }, MatteProcessor::nodeTag { "NODE" };

MatteProcessor::MatteProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                          .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false))
{
    auto raw = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    depth = raw (ParamID::depth);                       focus = raw (ParamID::focus);
    speed = raw (ParamID::speed);                       rangeLow = raw (ParamID::rangeLow);
    rangeHigh = raw (ParamID::rangeHigh);               balance = raw (ParamID::balance);
    toneProtect = raw (ParamID::toneProtect);           transientProtect = raw (ParamID::transientProtect);
    brightnessKeep = raw (ParamID::brightnessKeep);     phase = raw (ParamID::phase);
    stereo = raw (ParamID::stereo);                     sidechain = raw (ParamID::sidechain);
    delta = raw (ParamID::delta);                       mix = raw (ParamID::mix);
    output = raw (ParamID::output);                     autoGain = raw (ParamID::autoGain);
    learnLength = raw (ParamID::learnLength);

    // Reduction shown in the host's own mixer, kept out of the saved state.
    addParameter (hostGrMeter = new rba::GainReductionMeter());
    startTimerHz (20);
}

bool MatteProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono())
        return false;
    if (layouts.getMainInputChannelSet() != out)
        return false;
    if (layouts.inputBuses.size() > 1)
    {
        const auto sc = layouts.getChannelSet (true, 1);
        if (! sc.isDisabled() && sc != juce::AudioChannelSet::stereo() && sc != juce::AudioChannelSet::mono())
            return false;
    }
    return true;
}

void MatteProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    hostBypass.prepare (sampleRate, samplesPerBlock, juce::jmax (1, getMainBusNumOutputChannels()));
    engine.prepare (sampleRate, samplesPerBlock, getMainBusNumOutputChannels());
    const int latency = engine.latencyFor (currentParams());
    wantedLatency = latency;
    setLatencySamples (latency);
    dryBuffer.setSize (juce::jmax (1, getMainBusNumOutputChannels()), samplesPerBlock);
    gapPeriod = juce::roundToInt (sampleRate * 40.0);
    gapLength = juce::roundToInt (sampleRate * 1.5);
    evaluationClock = 0;
}

void MatteProcessor::handleAsyncUpdate()
{
    setLatencySamples (wantedLatency.load());
}

MatteEngine::Params MatteProcessor::currentParams() const
{
    MatteEngine::Params p;
    auto& a = p.analysis;
    a.depthDb = depth->load();
    a.focus = focus->load() / 100.0f;
    a.speed = speed->load() / 100.0f;
    a.lowHz = juce::jmin (rangeLow->load(), rangeHigh->load());
    a.highHz = juce::jmax (rangeLow->load(), rangeHigh->load());
    a.balance = balance->load() / 100.0f;
    a.toneProtect = toneProtect->load() > 0.5f;
    a.transientProtect = transientProtect->load() > 0.5f;
    a.brightnessKeep = brightnessKeep->load() > 0.5f;
    p.phase = (MatteEngine::Phase) juce::jlimit (0, 2, juce::roundToInt (phase->load()));
    p.stereo = (MatteEngine::Stereo) juce::jlimit (0, 2, juce::roundToInt (stereo->load()));
    p.external = sidechain->load() > 0.5f;
    p.delta = delta->load() > 0.5f;
    p.mix = mix->load() / 100.0f;
    p.outputDb = output->load();
    p.autoGain = autoGain->load() > 0.5f;
    return p;
}

void MatteProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    auto main = getBusBuffer (buffer, false, 0);
    const int numSamples = main.getNumSamples();
    for (int ch = getMainBusNumInputChannels(); ch < main.getNumChannels(); ++ch)
        main.clear (ch, 0, numSamples);
    rba::HostBypass::sanitize (buffer);   // NaN / Inf from upstream (side-chain included) never reach the DSP
    hostBypass.begin (main, getMainBusNumInputChannels());

    juce::AudioBuffer<float> sideBuffer;
    const juce::AudioBuffer<float>* side = nullptr;
    if (getBusCount (true) > 1)
        if (auto* bus = getBus (true, 1); bus != nullptr && bus->isEnabled() && bus->getNumberOfChannels() > 0)
        {
            sideBuffer = getBusBuffer (buffer, true, 1);
            side = &sideBuffer;
        }

    const auto params = currentParams();
    const int latency = engine.latencyFor (params);
    if (latency != wantedLatency.load())
    {
        wantedLatency = latency;
        triggerAsyncUpdate();
    }

    const bool unlicensed = RBA_EVALUATION_GAPS && licence->grant() != expectedGrant;
    if (unlicensed)
    {
        dryBuffer.setSize (main.getNumChannels(), numSamples, false, false, true);
        for (int ch = 0; ch < main.getNumChannels(); ++ch)
            dryBuffer.copyFrom (ch, 0, main, ch, 0, numSamples);
    }

    engine.process (main, side, params);
    hostGrMeter->setGainReductionDb (engine.currentCutDb());

    if (unlicensed)
        applyEvaluationGaps (main, numSamples);
    guard->noteBlock (numSamples, getSampleRate(), unlicensed, RBA_EVALUATION_GAPS);
    guard->process (main, guardVoice);
    hostBypass.end (main, wantedLatency.load(), hostBypassed);
}

//==============================================================================
void MatteProcessor::startLearn()
{
    engine.startLearn (Choices::learnSeconds (juce::roundToInt (learnLength->load())));
}

void MatteProcessor::timerCallback() { pollLearn(); }

void MatteProcessor::pollLearn()
{
    if (engine.finishPendingLearn (currentParams().analysis))
    {
        writeMapToState();
        if (onMapChanged) onMapChanged();
    }
}

void MatteProcessor::setNodes (const std::vector<rba::resonance::Node>& nodes)
{
    engine.map.setNodes (nodes);
    writeMapToState();
    if (onMapChanged) onMapChanged();
}

void MatteProcessor::writeMapToState()
{
    auto old = apvts.state.getChildWithName (mapTag);
    if (old.isValid())
        apvts.state.removeChild (old, nullptr);
    juce::ValueTree map (mapTag);
    for (const auto& n : engine.map.getNodes())
    {
        juce::ValueTree t (nodeTag);
        t.setProperty ("hz", n.hz, nullptr);
        t.setProperty ("excess", n.excessDb, nullptr);
        t.setProperty ("cut", n.cutDb, nullptr);
        t.setProperty ("width", n.widthOct, nullptr);
        t.setProperty ("enabled", n.enabled, nullptr);
        t.setProperty ("locked", n.locked, nullptr);
        map.appendChild (t, nullptr);
    }
    apvts.state.appendChild (map, nullptr);
}

void MatteProcessor::readMapFromState()
{
    std::vector<rba::resonance::Node> nodes;
    const auto map = apvts.state.getChildWithName (mapTag);
    for (int i = 0; i < map.getNumChildren(); ++i)
    {
        const auto t = map.getChild (i);
        rba::resonance::Node n;
        n.hz = juce::jlimit (20.0f, 20000.0f, (float) t.getProperty ("hz", 1000.0f));
        n.excessDb = juce::jlimit (0.0f, 24.0f, (float) t.getProperty ("excess", 0.0f));
        n.cutDb = juce::jlimit (0.0f, 12.0f, (float) t.getProperty ("cut", 0.0f));
        n.widthOct = juce::jlimit (1.0f / 24.0f, 2.0f, (float) t.getProperty ("width", 0.25f));
        n.enabled = (bool) t.getProperty ("enabled", true);
        n.locked = (bool) t.getProperty ("locked", false);
        nodes.push_back (n);
    }
    engine.map.setNodes (nodes);
}

//==============================================================================
const std::vector<rba::state::Migration>& MatteProcessor::stateMigrations()
{
    // One step per stateVersion bump, oldest first. Never edit a released step.
    static const std::vector<rba::state::Migration> steps {};
    return steps;
}

void MatteProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    rba::state::save (apvts, stateVersion, destData);
}

void MatteProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (rba::state::load (apvts, data, sizeInBytes, stateVersion, stateMigrations()))
    {
        readMapFromState();
        juce::MessageManager::callAsync ([safe = juce::WeakReference<MatteProcessor> (this)]
        {
            if (safe != nullptr && safe->onMapChanged) safe->onMapChanged();
        });
    }
}

void MatteProcessor::applyEvaluationGaps (juce::AudioBuffer<float>& buffer, int numSamples)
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

juce::AudioProcessorEditor* MatteProcessor::createEditor()
{
    return new MatteEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MatteProcessor();
}
