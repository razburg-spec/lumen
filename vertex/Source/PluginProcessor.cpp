#include "PluginProcessor.h"
#include "PluginEditor.h"

VertexProcessor::VertexProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    auto raw = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    mode = raw (ParamID::mode);               input = raw (ParamID::input);
    ceiling = raw (ParamID::ceiling);         truePeak = raw (ParamID::truePeak);
    release = raw (ParamID::release);         autoRelease = raw (ParamID::autoRelease);
    lookahead = raw (ParamID::lookahead);     soft = raw (ParamID::soft);
    bassProtect = raw (ParamID::bassProtect); bassFreq = raw (ParamID::bassFreq);
    warmth = raw (ParamID::warmth);           width = raw (ParamID::width);
    monoBass = raw (ParamID::monoBass);       oversample = raw (ParamID::oversample);
    renderOs = raw (ParamID::renderOs);       phase = raw (ParamID::phase);
    delta = raw (ParamID::delta);             levelMatch = raw (ParamID::levelMatch);
    dither = raw (ParamID::dither);
    zoneLink = raw (ParamID::zoneLink);       processLfe = raw (ParamID::processLfe);

    // Gain reduction shown in the host's own mixer (Pro Tools: the bar next to the channel meter).
    // Added after every other parameter and kept out of the saved state.
    addParameter (hostGrMeter = new rba::GainReductionMeter());
}

bool VertexProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    // Mono, stereo and every speaker layout from 5.0 to 9.1.6 (rba/Immersive.h), same in and out.
    const auto out = layouts.getMainOutputChannelSet();
    return rba::immersive::isSupported (out) && layouts.getMainInputChannelSet() == out;
}

void VertexProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.setLayout (busLayout());
    hostBypass.prepare (sampleRate, samplesPerBlock, juce::jmax (1, getMainBusNumOutputChannels()));
    switchFade.prepare (sampleRate);
    engine.prepare (sampleRate, samplesPerBlock, getMainBusNumOutputChannels());
    const int latency = engine.latencyFor (currentParams());
    wantedLatency = latency;
    setLatencySamples (latency);
    dryBuffer.setSize (juce::jmax (1, getMainBusNumOutputChannels()), samplesPerBlock);
    gapPeriod = juce::roundToInt (sampleRate * 40.0);
    gapLength = juce::roundToInt (sampleRate * 1.5);
    evaluationClock = 0;
}

void VertexProcessor::handleAsyncUpdate()
{
    setLatencySamples (wantedLatency.load());
}

VertexEngine::Params VertexProcessor::currentParams() const
{
    VertexEngine::Params p;
    p.mode = mode->load() > 0.5f ? VertexEngine::Mode::ember : VertexEngine::Mode::glass;
    p.inputDb = input->load();
    p.ceilingDb = ceiling->load();
    p.truePeak = truePeak->load() > 0.5f;
    p.releaseMs = release->load();
    p.autoRelease = autoRelease->load() > 0.5f;
    p.lookaheadMs = lookahead->load();
    p.softEnvelope = soft->load() > 0.5f;
    p.bassProtect = bassProtect->load() / 100.0f;
    p.bassFreqHz = bassFreq->load();
    p.warmth = warmth->load() / 100.0f;
    p.width = width->load() / 100.0f;
    p.monoBassHz = monoBass->load() <= 21.0f ? 0.0f : monoBass->load();
    p.oversamplingStages = juce::jlimit (0, 4, juce::roundToInt (oversample->load()));
    p.renderStages = Choices::renderStages (juce::roundToInt (renderOs->load()));
    p.linearPhase = phase->load() < 0.5f;
    p.offline = isNonRealtime();
    p.delta = delta->load() > 0.5f;
    p.levelMatch = levelMatch->load() > 0.5f;
    p.ditherBits = Choices::ditherBits (juce::roundToInt (dither->load()));
    p.zoneLink = zoneLink->load() / 100.0f;
    p.processLfe = processLfe->load() > 0.5f;
    return p;
}

void VertexProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    auto main = getBusBuffer (buffer, false, 0);
    const int numSamples = main.getNumSamples();
    for (int ch = getMainBusNumInputChannels(); ch < main.getNumChannels(); ++ch)
        main.clear (ch, 0, numSamples);
    rba::HostBypass::sanitize (buffer);   // NaN / Inf from upstream (side-chain included) never reach the DSP
    hostBypass.begin (main, getMainBusNumInputChannels());

    auto params = currentParams();
    const auto& k = switchFade.choose (SwitchKey { params.oversamplingStages, params.renderStages, params.lookaheadMs, params.linearPhase, params.softEnvelope, params.delta }, numSamples);
    params.oversamplingStages = k.os; params.renderStages = k.render; params.lookaheadMs = k.la;
    params.linearPhase = k.linear; params.softEnvelope = k.soft; params.delta = k.delta;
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

    engine.process (main, params);
    switchFade.apply (main, [&] (const SwitchKey& kk) { auto q = params; q.oversamplingStages = kk.os; q.renderStages = kk.render; q.lookaheadMs = kk.la; q.linearPhase = kk.linear; q.softEnvelope = kk.soft; return engine.latencyFor (q); });
    hostGrMeter->setGainReductionDb (engine.meters.gainReductionDb.load());

    if (unlicensed)
        applyEvaluationGaps (main, numSamples);
    guard->noteBlock (numSamples, getSampleRate(), unlicensed, RBA_EVALUATION_GAPS);
    guard->process (main, guardVoice);
    hostBypass.end (main, wantedLatency.load(), hostBypassed);
}

const std::vector<rba::state::Migration>& VertexProcessor::stateMigrations()
{
    // One step per stateVersion bump, oldest first. Never edit a released step.
    static const std::vector<rba::state::Migration> steps {};
    return steps;
}

void VertexProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    rba::state::save (apvts, stateVersion, destData);
}

void VertexProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    rba::state::load (apvts, data, sizeInBytes, stateVersion, stateMigrations());
}

void VertexProcessor::applyEvaluationGaps (juce::AudioBuffer<float>& buffer, int numSamples)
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

juce::AudioProcessorEditor* VertexProcessor::createEditor()
{
    return new VertexEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new VertexProcessor();
}
