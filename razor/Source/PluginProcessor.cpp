#include "PluginProcessor.h"
#include "PluginEditor.h"

RazorProcessor::RazorProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    auto raw = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    drive = raw (ParamID::drive);           ceiling = raw (ParamID::ceiling);
    shape = raw (ParamID::shape);           warmth = raw (ParamID::warmth);
    split = raw (ParamID::split);           transient = raw (ParamID::transient);
    body = raw (ParamID::body);             speed = raw (ParamID::speed);
    bands = raw (ParamID::bands);           crossover = raw (ParamID::crossover);
    lowBand = raw (ParamID::lowBand);       highBand = raw (ParamID::highBand);
    stereo = raw (ParamID::stereo);         mix = raw (ParamID::mix);
    oversample = raw (ParamID::oversample); renderOs = raw (ParamID::renderOs);
    lock = raw (ParamID::lock);             delta = raw (ParamID::delta);
    levelMatch = raw (ParamID::levelMatch);
    zoneLink = raw (ParamID::zoneLink);     processLfe = raw (ParamID::processLfe);

    // Gain reduction shown in the host's own mixer (Pro Tools: the bar next to the channel meter).
    // Added after every other parameter and kept out of the saved state.
    addParameter (hostGrMeter = new rba::GainReductionMeter());
}

bool RazorProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    // Mono, stereo and every speaker layout from 5.0 to 9.1.6 (rba/Immersive.h), same in and out.
    const auto out = layouts.getMainOutputChannelSet();
    return rba::immersive::isSupported (out) && layouts.getMainInputChannelSet() == out;
}

void RazorProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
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

void RazorProcessor::handleAsyncUpdate()
{
    setLatencySamples (wantedLatency.load());
}

RazorEngine::Params RazorProcessor::currentParams() const
{
    RazorEngine::Params p;
    p.driveDb = drive->load();
    p.ceilingDb = ceiling->load();
    p.shape = shape->load() / 100.0f;
    p.warmth = warmth->load() / 100.0f;
    p.split = split->load() > 0.5f;
    p.transientDb = transient->load();
    p.bodyDb = body->load();
    p.speedMs = speed->load();
    p.bands = bands->load() > 0.5f;
    p.crossoverHz = crossover->load();
    p.lowDb = lowBand->load();
    p.highDb = highBand->load();
    p.stereo = stereo->load() > 0.5f ? RazorEngine::Stereo::midSide : RazorEngine::Stereo::leftRight;
    p.mix = mix->load() / 100.0f;
    p.oversamplingStages = juce::jlimit (0, 4, juce::roundToInt (oversample->load()));
    p.renderStages = Choices::renderStages (juce::roundToInt (renderOs->load()));
    p.offline = isNonRealtime();
    p.lock = lock->load() > 0.5f;
    p.delta = delta->load() > 0.5f;
    p.levelMatch = levelMatch->load() > 0.5f;
    p.zoneLink = zoneLink->load() / 100.0f;
    p.processLfe = processLfe->load() > 0.5f;
    return p;
}

void RazorProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    auto main = getBusBuffer (buffer, false, 0);
    const int numSamples = main.getNumSamples();
    for (int ch = getMainBusNumInputChannels(); ch < main.getNumChannels(); ++ch)
        main.clear (ch, 0, numSamples);
    rba::HostBypass::sanitize (buffer);   // NaN / Inf from upstream (side-chain included) never reach the DSP
    hostBypass.begin (main, getMainBusNumInputChannels());

    auto params = currentParams();
    const auto& k = switchFade.choose (SwitchKey { params.oversamplingStages, params.renderStages, params.stereo == RazorEngine::Stereo::midSide, params.bands, params.delta }, numSamples);
    params.oversamplingStages = k.os; params.renderStages = k.render; params.bands = k.bands; params.delta = k.delta;
    params.stereo = k.midSide ? RazorEngine::Stereo::midSide : RazorEngine::Stereo::leftRight;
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
    switchFade.apply (main, [&] (const SwitchKey& kk) { auto q = params; q.oversamplingStages = kk.os; q.renderStages = kk.render; return engine.latencyFor (q); });
    hostGrMeter->setGainReductionDb (engine.meters.clipDb.load());

    if (unlicensed)
        applyEvaluationGaps (main, numSamples);
    guard->noteBlock (numSamples, getSampleRate(), unlicensed, RBA_EVALUATION_GAPS);
    guard->process (main, guardVoice);
    hostBypass.end (main, wantedLatency.load(), hostBypassed);
}

const std::vector<rba::state::Migration>& RazorProcessor::stateMigrations()
{
    // One step per stateVersion bump, oldest first. Never edit a released step.
    static const std::vector<rba::state::Migration> steps {};
    return steps;
}

void RazorProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    rba::state::save (apvts, stateVersion, destData);
}

void RazorProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    rba::state::load (apvts, data, sizeInBytes, stateVersion, stateMigrations());
}

void RazorProcessor::applyEvaluationGaps (juce::AudioBuffer<float>& buffer, int numSamples)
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

juce::AudioProcessorEditor* RazorProcessor::createEditor()
{
    return new RazorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new RazorProcessor();
}
