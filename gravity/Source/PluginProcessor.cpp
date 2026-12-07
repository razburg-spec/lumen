#include "PluginProcessor.h"
#include "PluginEditor.h"

GravityProcessor::GravityProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                          .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false))
{
    using namespace ParamID;
    mode        = apvts.getRawParameterValue (ParamID::mode);
    topology    = apvts.getRawParameterValue (ParamID::topology);
    threshold   = apvts.getRawParameterValue (ParamID::threshold);
    ratio       = apvts.getRawParameterValue (ParamID::ratio);
    attack      = apvts.getRawParameterValue (ParamID::attack);
    release     = apvts.getRawParameterValue (ParamID::release);
    releaseMode = apvts.getRawParameterValue (ParamID::releaseMode);
    syncNote    = apvts.getRawParameterValue (ParamID::syncNote);
    detector    = apvts.getRawParameterValue (ParamID::detector);
    scHpf       = apvts.getRawParameterValue (ParamID::scHpf);
    extKey      = apvts.getRawParameterValue (ParamID::extKey);
    color       = apvts.getRawParameterValue (ParamID::color);
    oversample  = apvts.getRawParameterValue (ParamID::oversample);
    mix         = apvts.getRawParameterValue (ParamID::mix);
    makeup      = apvts.getRawParameterValue (ParamID::makeup);
    autoGain    = apvts.getRawParameterValue (ParamID::autoGain);
    zoneLink    = apvts.getRawParameterValue (ParamID::zoneLink);
    processLfe  = apvts.getRawParameterValue (ParamID::processLfe);
    linkGroup   = apvts.getRawParameterValue (ParamID::linkGroup);

    // Gain reduction shown in the host's own mixer (Pro Tools: the bar next to the channel meter).
    // Added after every other parameter and kept out of the saved state.
    addParameter (hostGrMeter = new rba::GainReductionMeter());
}

bool GravityProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    // Mono, stereo and every speaker layout from 5.0 to 9.1.6 (rba/Immersive.h), same in and out.
    const auto out = layouts.getMainOutputChannelSet();
    if (! rba::immersive::isSupported (out))
        return false;
    if (layouts.getMainInputChannelSet() != out)
        return false;
    if (layouts.inputBuses.size() > 1)
    {
        const auto key = layouts.getChannelSet (true, 1);
        if (! key.isDisabled() && key != juce::AudioChannelSet::stereo() && key != juce::AudioChannelSet::mono())
            return false;
    }
    return true;
}

bool GravityProcessor::hasExternalKeyBus() const
{
    auto* bus = getBus (true, 1);
    return bus != nullptr && bus->isEnabled() && bus->getNumberOfChannels() > 0;
}

void GravityProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.setLayout (busLayout());
    hostBypass.prepare (sampleRate, samplesPerBlock, juce::jmax (1, getMainBusNumOutputChannels()));
    switchFade.prepare (sampleRate);
    engine.prepare (sampleRate, samplesPerBlock, getMainBusNumOutputChannels());
    wantedLatency = engine.latencyFor (currentParams());
    setLatencySamples (wantedLatency.load());
    dryBuffer.setSize (juce::jmax (1, getMainBusNumOutputChannels()), samplesPerBlock);
    gapPeriod = juce::roundToInt (sampleRate * 40.0);
    gapLength = juce::roundToInt (sampleRate * 1.5);
    evaluationClock = 0;
}

GravityEngine::Params GravityProcessor::currentParams() const
{
    GravityEngine::Params p;
    p.mode = juce::roundToInt (mode->load());
    p.topology = topology->load() > 0.5f ? GravityEngine::Topology::feedback : GravityEngine::Topology::feedForward;
    p.thresholdDb = threshold->load();
    p.ratio = Choices::ratioValue (juce::roundToInt (ratio->load()));
    p.attackMs = Choices::attackMs (juce::roundToInt (attack->load()));
    p.releaseMs = release->load();
    p.releaseMode = (GravityEngine::ReleaseMode) juce::jlimit (0, 2, juce::roundToInt (releaseMode->load()));
    p.syncBeats = Choices::syncBeats (juce::roundToInt (syncNote->load()));
    p.bpm = hostBpm.load();
    p.detector = detector->load() / 100.0f;
    p.scHpfHz = scHpf->load();
    p.externalKey = extKey->load() > 0.5f;
    p.color = color->load() / 100.0f;
    p.oversampling = juce::jlimit (0, 2, juce::roundToInt (oversample->load()));
    p.mix = mix->load() / 100.0f;
    p.makeupDb = makeup->load();
    p.autoGain = autoGain->load() > 0.5f;
    p.zoneLink = zoneLink->load() / 100.0f;
    p.processLfe = processLfe->load() > 0.5f;
    p.linkGroup = juce::jlimit (0, GainLink::numGroups, juce::roundToInt (linkGroup->load()));
    return p;
}

void GravityProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (auto* head = getPlayHead())
        if (auto pos = head->getPosition())
            if (auto bpm = pos->getBpm())
                hostBpm.store (*bpm);

    auto main = getBusBuffer (buffer, false, 0);
    const int numSamples = main.getNumSamples();
    for (int ch = getMainBusNumInputChannels(); ch < main.getNumChannels(); ++ch)
        main.clear (ch, 0, numSamples);
    rba::HostBypass::sanitize (buffer);
    auto params = currentParams();
    const auto& k = switchFade.choose (SwitchKey { params.oversampling, params.mode }, numSamples);
    params.oversampling = k.oversampling;
    params.mode = k.mode;
    {
        const int latency = engine.latencyFor (params);
        if (latency != wantedLatency.load())
        {
            wantedLatency = latency;
            triggerAsyncUpdate();
        }
    }   // NaN / Inf from upstream (side-chain included) never reach the DSP
    hostBypass.begin (main, getMainBusNumInputChannels());

    juce::AudioBuffer<float> key;
    const juce::AudioBuffer<float>* keyPtr = nullptr;
    if (hasExternalKeyBus())
    {
        key = getBusBuffer (buffer, true, 1);
        keyPtr = &key;
    }

    const bool unlicensed = RBA_EVALUATION_GAPS && licence->grant() != expectedGrant;
    if (unlicensed)
    {
        dryBuffer.setSize (main.getNumChannels(), numSamples, false, false, true);
        for (int ch = 0; ch < main.getNumChannels(); ++ch)
            dryBuffer.copyFrom (ch, 0, main, ch, 0, numSamples);
    }

    engine.process (main, keyPtr, params);
    switchFade.apply (main, [&] (const SwitchKey& kk) { auto q = params; q.oversampling = kk.oversampling; return engine.latencyFor (q); });
    hostGrMeter->setGainReductionDb (engine.meters.gainReductionDb.load());

    if (unlicensed)
        applyEvaluationGaps (main, numSamples);
    guard->noteBlock (numSamples, getSampleRate(), unlicensed, RBA_EVALUATION_GAPS);
    guard->process (main, guardVoice);
    hostBypass.end (main, wantedLatency.load(), hostBypassed);
}

const std::vector<rba::state::Migration>& GravityProcessor::stateMigrations()
{
    // One step per stateVersion bump, oldest first. Never edit a released step.
    static const std::vector<rba::state::Migration> steps {};
    return steps;
}

void GravityProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    rba::state::save (apvts, stateVersion, destData);
}

void GravityProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    rba::state::load (apvts, data, sizeInBytes, stateVersion, stateMigrations());
}

void GravityProcessor::applyEvaluationGaps (juce::AudioBuffer<float>& buffer, int numSamples)
{
    if (gapPeriod <= 0)
        return;
    const int numCh = juce::jmin (buffer.getNumChannels(), dryBuffer.getNumChannels());
    for (int i = 0; i < numSamples; ++i)
    {
        const auto phase = (evaluationClock + i) % gapPeriod;
        if (phase >= gapPeriod / 2 && phase < gapPeriod / 2 + gapLength)
            for (int ch = 0; ch < numCh; ++ch)
                buffer.setSample (ch, i, dryBuffer.getSample (ch, i));
    }
    evaluationClock += numSamples;
}

juce::AudioProcessorEditor* GravityProcessor::createEditor()
{
    return new GravityEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new GravityProcessor();
}
