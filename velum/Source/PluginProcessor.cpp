#include "PluginProcessor.h"
#include "PluginEditor.h"

VelumProcessor::VelumProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    auto raw = [this] (const juce::String& id) { return apvts.getRawParameterValue (id); };
    mode = raw (ParamID::mode);               amount = raw (ParamID::amount);
    singleFreq = raw (ParamID::singleFreq);   singleWidth = raw (ParamID::singleWidth);
    singleRange = raw (ParamID::singleRange); wide = raw (ParamID::wide);
    shFreq = raw (ParamID::shFreq);           shWidth = raw (ParamID::shWidth);     shRange = raw (ParamID::shRange);
    sFreq = raw (ParamID::sFreq);             sWidth = raw (ParamID::sWidth);       sRange = raw (ParamID::sRange);
    senseRange = raw (ParamID::senseRange);   speed = raw (ParamID::speed);
    character = raw (ParamID::character);     follow = raw (ParamID::follow);
    lookahead = raw (ParamID::lookahead);     mix = raw (ParamID::mix);
    output = raw (ParamID::output);           listen = raw (ParamID::listen);
    for (int b = 0; b < VelumEngine::maxBands; ++b) { solo[(size_t) b] = raw (ParamID::solo (b)); bypass[(size_t) b] = raw (ParamID::bypass (b)); senseShift[(size_t) b] = raw (ParamID::senseShift (b)); }
    stereo = raw (ParamID::stereo);           phase = raw (ParamID::phase);

    // Gain reduction shown in the host's own mixer (Pro Tools: the bar next to the channel meter).
    // Added after every other parameter and kept out of the saved state.
    addParameter (hostGrMeter = new rba::GainReductionMeter());
}

bool VelumProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void VelumProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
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

void VelumProcessor::handleAsyncUpdate()
{
    setLatencySamples (wantedLatency.load());
}

VelumEngine::Params VelumProcessor::currentParams() const
{
    VelumEngine::Params p;
    p.mode = (VelumEngine::Mode) juce::jlimit (0, 2, juce::roundToInt (mode->load()));
    p.amount = amount->load() / 100.0f;
    p.single = { singleFreq->load(), singleWidth->load(), singleRange->load(), -8.0f };
    p.wide = wide->load() > 0.5f;
    p.sh = { shFreq->load(), shWidth->load(), shRange->load(), -8.0f };
    p.s = { sFreq->load(), sWidth->load(), sRange->load(), -8.0f };
    p.senseRangeDb = senseRange->load();
    p.speed = speed->load() / 100.0f;
    p.character = character->load() / 100.0f;
    p.follow = follow->load() / 100.0f;
    p.lookaheadMs = lookahead->load();
    p.mix = mix->load() / 100.0f;
    p.outputDb = output->load();
    p.listen = listen->load() > 0.5f;
    for (int b = 0; b < VelumEngine::maxBands; ++b)
    {
        p.solo[(size_t) b] = solo[(size_t) b]->load() > 0.5f;
        p.bypass[(size_t) b] = bypass[(size_t) b]->load() > 0.5f;
        p.senseShift[(size_t) b] = senseShift[(size_t) b]->load();
    }
    p.midSide = stereo->load() > 0.5f;
    p.phase = (VelumEngine::Phase) juce::jlimit (0, 2, juce::roundToInt (phase->load()));
    return p;
}

void VelumProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    auto main = getBusBuffer (buffer, false, 0);
    const int numSamples = main.getNumSamples();
    for (int ch = getMainBusNumInputChannels(); ch < main.getNumChannels(); ++ch)
        main.clear (ch, 0, numSamples);
    rba::HostBypass::sanitize (buffer);   // NaN / Inf from upstream (side-chain included) never reach the DSP
    hostBypass.begin (main, getMainBusNumInputChannels());

    const auto params = currentParams();
    const int latency = engine.latencyFor (params);
    if (latency != wantedLatency.load())
    {
        wantedLatency = latency;
        triggerAsyncUpdate();
    }

    // Sense learns the singer by itself the first time it hears them (no button to remember).
    if (! autoLearnTried && params.mode == VelumEngine::Mode::sense && ! engine.mapValid.load()
        && engine.learnState.load() == VelumEngine::learnIdle && ! isNonRealtime()
        && main.getMagnitude (0, numSamples) > 0.003f)
    {
        autoLearnTried = true;
        engine.startLearn();
    }

    const bool unlicensed = RBA_EVALUATION_GAPS && licence->grant() != expectedGrant;
    if (unlicensed)
    {
        dryBuffer.setSize (main.getNumChannels(), numSamples, false, false, true);
        for (int ch = 0; ch < main.getNumChannels(); ++ch)
            dryBuffer.copyFrom (ch, 0, main, ch, 0, numSamples);
    }

    engine.process (main, params);
    hostGrMeter->setGainReductionDb (engine.meters.grDb.load());

    if (unlicensed)
        applyEvaluationGaps (main, numSamples);
    guard->noteBlock (numSamples, getSampleRate(), unlicensed, RBA_EVALUATION_GAPS);
    guard->process (main, guardVoice);
    hostBypass.end (main, wantedLatency.load(), hostBypassed);
}

const std::vector<rba::state::Migration>& VelumProcessor::stateMigrations()
{
    // One step per stateVersion bump, oldest first. Never edit a released step.
    static const std::vector<rba::state::Migration> steps {};
    return steps;
}

juce::ValueTree VelumProcessor::mapToTree (const VelumEngine::LearnMap& m)
{
    juce::ValueTree t ("LearnMap");
    for (int b = 0; b < m.numBands; ++b)
    {
        juce::ValueTree band ("Band");
        band.setProperty ("freq", m.bands[(size_t) b].freq, nullptr);
        band.setProperty ("oct", m.bands[(size_t) b].octaves, nullptr);
        band.setProperty ("weight", m.bands[(size_t) b].rangeDb, nullptr);
        band.setProperty ("typical", m.bands[(size_t) b].typicalRel, nullptr);
        t.appendChild (band, nullptr);
    }
    return t;
}

VelumEngine::LearnMap VelumProcessor::treeToMap (const juce::ValueTree& t)
{
    VelumEngine::LearnMap m;
    for (int i = 0; i < t.getNumChildren() && m.numBands < VelumEngine::maxBands; ++i)
    {
        const auto band = t.getChild (i);
        VelumEngine::Band b;
        b.freq = juce::jlimit (1000.0f, 20000.0f, (float) band.getProperty ("freq", 7000.0f));
        b.octaves = juce::jlimit (0.2f, 2.0f, (float) band.getProperty ("oct", 0.8f));
        b.rangeDb = juce::jlimit (0.0f, 1.0f, (float) band.getProperty ("weight", 1.0f));
        b.typicalRel = juce::jlimit (-30.0f, 0.0f, (float) band.getProperty ("typical", -8.0f));
        m.bands[(size_t) m.numBands++] = b;
    }
    return m;
}

void VelumProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    // Same format as rba::state::save, plus the learned map as a child, so it is saved with the session.
    auto state = apvts.copyState();
    for (auto old = state.getChildWithName ("LearnMap"); old.isValid(); old = state.getChildWithName ("LearnMap"))
        state.removeChild (old, nullptr);
    const auto m = engine.map();
    if (m.valid())
        state.appendChild (mapToTree (m), nullptr);
    state.setProperty (rba::state::versionProperty, stateVersion, nullptr);
    state.setProperty (rba::state::pluginVersionProperty, JucePlugin_VersionString, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void VelumProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    rba::state::load (apvts, data, sizeInBytes, stateVersion, stateMigrations());
    const auto saved = treeToMap (apvts.state.getChildWithName ("LearnMap"));
    engine.setMap (saved);
    if (saved.valid())
    {
        autoLearnTried = true;   // this session already knows its singer
        engine.learnState = VelumEngine::learnDone;
    }
}

void VelumProcessor::applyEvaluationGaps (juce::AudioBuffer<float>& buffer, int numSamples)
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

juce::AudioProcessorEditor* VelumProcessor::createEditor()
{
    return new VelumEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new VelumProcessor();
}
