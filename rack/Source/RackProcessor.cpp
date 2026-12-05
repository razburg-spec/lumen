#include "RackProcessor.h"
#include "RackEditor.h"

UnitParameter::UnitParameter (const juce::String& unitKey, const juce::String& unitName, juce::AudioProcessorParameter& p, const juce::String& innerId)
    : AudioProcessorParameterWithID (juce::ParameterID { unitKey + "_" + innerId, 1 }, unitName + " " + p.getName (64),
                                     juce::AudioProcessorParameterWithIDAttributes().withLabel (p.getLabel())),
      inner (&p)
{
    inner->addListener (this);
}

void UnitParameter::detach()
{
    if (inner != nullptr)
        inner->removeListener (this);
    inner = nullptr;
}

void UnitParameter::setValue (float v)
{
    if (inner == nullptr)
        return;
    // From the host: move the unit's parameter and let its interface follow, without echoing back.
    fromHost = true;
    inner->setValue (v);
    inner->sendValueChangedMessageToListeners (v);
    fromHost = false;
}

void UnitParameter::parameterValueChanged (int, float v)
{
    if (! fromHost.load())
        sendValueChangedMessageToListeners (v);   // a knob in the rack moved: tell the host
}

void UnitParameter::parameterGestureChanged (int, bool starting)
{
    if (starting) beginChangeGesture();
    else          endChangeGesture();
}

RackProcessor::RackProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    units.push_back (makeGravityUnit());
    units.push_back (makeVertexUnit());
    units.push_back (makeRazorUnit());   // added in 0.2: units are only ever appended (parameter order, sessions)
    // A new rack starts in the usual mastering order: Gravity, Shear, Vertex.
    const int startOrder[] = { 0, 2, 1 };
    for (size_t i = 0; i < units.size(); ++i)
        order[i] = startOrder[i];
    bypassDelay.resize (units.size());
    bypassPos.assign (units.size(), 0);
    addParameter (hostGrMeter = new rba::GainReductionMeter());

    // Host parameters, unit by unit (new units are only ever appended): the unit's bypass, then
    // every automatable parameter of the unit, under permanent IDs "<unit>_<parameter id>".
    // Parameters a unit gained later (Immersive, Link) come after all of them, so the host's list
    // keeps its old order.
    static const juce::StringArray laterIds { "zoneLink", "processLfe", "linkGroup" };
    auto addUnitParams = [this] (RackUnit& u, bool later)
    {
        for (auto* p : u.getProcessor().getParameters())
        {
            auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (p);
            if (withId == nullptr || ! p->isAutomatable() || p->isMetaParameter()
                || p->getCategory() != juce::AudioProcessorParameter::genericParameter
                || laterIds.contains (withId->getParameterID()) != later)
                continue;
            auto* f = new UnitParameter (u.getKey(), u.getName(), *p, withId->getParameterID());
            unitParams.push_back (f);
            addParameter (f);
        }
    };
    for (auto& u : units)
    {
        auto* b = new juce::AudioParameterBool (juce::ParameterID { "rack_" + u->getKey() + "_bypass", 1 }, u->getName() + " Bypass", false);
        bypassParams.push_back (b);
        addParameter (b);
        addUnitParams (*u, false);
    }
    for (auto& u : units)
        addUnitParams (*u, true);
}

RackProcessor::~RackProcessor()
{
    cancelPendingUpdate();
    for (auto* f : unitParams)
        f->detach();   // the units go before the parameters do
}

bool RackProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    // Mono, stereo and every speaker layout from 5.0 to 9.1.6 (rba/Immersive.h), same in and out:
    // every unit runs on the rack's own layout.
    const auto out = layouts.getMainOutputChannelSet();
    return rba::immersive::isSupported (out) && layouts.getMainInputChannelSet() == out;
}

void RackProcessor::prepareUnits()
{
    const int ch = juce::jmax (1, getMainBusNumOutputChannels());
    int total = 0;
    for (size_t i = 0; i < units.size(); ++i)
    {
        auto& p = units[i]->getProcessor();
        p.setNonRealtime (isNonRealtime());
        // The unit sees the rack's speaker layout (its own zones, LFE and meters follow it).
        auto layout = p.getBusesLayout();
        layout.getChannelSet (true, 0) = getChannelLayoutOfBus (true, 0);
        layout.getChannelSet (false, 0) = getChannelLayoutOfBus (false, 0);
        if (! p.setBusesLayout (layout))
            p.setPlayConfigDetails (ch, ch, rate, blockSize);
        p.setRateAndBufferSizeDetails (rate, blockSize);
        p.prepareToPlay (rate, blockSize);
        const int lat = p.getLatencySamples();
        bypassDelay[i].setSize (ch, juce::jmax (1, lat + 1));
        bypassDelay[i].clear();
        bypassPos[i] = 0;
        total += lat;
    }
    wantedLatency = total;
    setLatencySamples (total);
}

void RackProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    rate = sampleRate;
    blockSize = samplesPerBlock;
    prepareUnits();
}

void RackProcessor::releaseResources()
{
    for (auto& u : units)
        u->getProcessor().releaseResources();
}

std::vector<int> RackProcessor::getOrder() const
{
    std::vector<int> o;
    for (size_t i = 0; i < units.size(); ++i)
        o.push_back (order[i].load());
    return o;
}

void RackProcessor::moveUnit (int unitIndex, int delta)
{
    auto o = getOrder();
    auto it = std::find (o.begin(), o.end(), unitIndex);
    if (it == o.end()) return;
    const int pos = (int) std::distance (o.begin(), it);
    const int to = juce::jlimit (0, (int) o.size() - 1, pos + delta);
    if (to == pos) return;
    std::swap (o[(size_t) pos], o[(size_t) to]);
    for (size_t i = 0; i < o.size(); ++i)
        order[i] = o[i];
    layoutChanged.sendChangeMessage();
}

void RackProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    for (int ch = getMainBusNumInputChannels(); ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, n);

    int total = 0;
    float gr = 0.0f;
    for (size_t k = 0; k < units.size(); ++k)
    {
        const int idx = order[k].load();
        auto& p = units[(size_t) idx]->getProcessor();
        if (p.isNonRealtime() != isNonRealtime())
            p.setNonRealtime (isNonRealtime());
        const int lat = p.getLatencySamples();
        total += lat;

        if (bypassParams[(size_t) idx]->get())
        {
            // Keep the unit's latency so the chain never shifts in time.
            auto& d = bypassDelay[(size_t) idx];
            if (d.getNumSamples() < lat + 1)
            {
                d.setSize (buffer.getNumChannels(), lat + 1, false, true, true);   // rare: latency grew
                bypassPos[(size_t) idx] = 0;
            }
            const int len = lat + 1;
            int pos = bypassPos[(size_t) idx];
            for (int i = 0; i < n; ++i)
            {
                for (int ch = 0; ch < juce::jmin (buffer.getNumChannels(), d.getNumChannels()); ++ch)
                {
                    const float x = buffer.getSample (ch, i);
                    d.setSample (ch, pos, x);
                    buffer.setSample (ch, i, d.getSample (ch, (pos + 1) % len));
                }
                pos = (pos + 1) % len;
            }
            bypassPos[(size_t) idx] = pos;
        }
        else
        {
            p.processBlock (buffer, midi);
            gr += units[(size_t) idx]->getGainReductionDb();
        }
    }
    hostGrMeter->setGainReductionDb (gr);
    if (total != wantedLatency.load())
    {
        wantedLatency = total;
        triggerAsyncUpdate();
    }
}

void RackProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::XmlElement root ("ProPartnerRack");
    root.setAttribute ("version", 1);
    root.setAttribute ("expanded", units[(size_t) juce::jlimit (0, (int) units.size() - 1, expandedUnit)]->getKey());
    juce::StringArray orderKeys;
    for (int idx : getOrder())
        orderKeys.add (units[(size_t) idx]->getKey());
    root.setAttribute ("order", orderKeys.joinIntoString (","));
    for (size_t i = 0; i < units.size(); ++i)
    {
        juce::MemoryBlock state;
        units[i]->getProcessor().getStateInformation (state);
        auto* e = root.createNewChildElement ("Unit");
        e->setAttribute ("key", units[i]->getKey());
        e->setAttribute ("bypassed", bypassParams[i]->get());
        e->setAttribute ("state", state.toBase64Encoding());
    }
    copyXmlToBinary (root, dest);
}

void RackProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName ("ProPartnerRack"))
        return;
    auto indexOf = [this] (const juce::String& key)
    {
        for (size_t i = 0; i < units.size(); ++i)
            if (units[i]->getKey() == key) return (int) i;
        return -1;
    };
    for (auto* e : xml->getChildWithTagNameIterator ("Unit"))
    {
        const int i = indexOf (e->getStringAttribute ("key"));
        if (i < 0) continue;   // a unit this build doesn't have
        *bypassParams[(size_t) i] = e->getBoolAttribute ("bypassed", false);
        juce::MemoryBlock state;
        if (state.fromBase64Encoding (e->getStringAttribute ("state")))
            units[(size_t) i]->getProcessor().setStateInformation (state.getData(), (int) state.getSize());
    }
    // Order: saved units first, in their order; units added in newer builds go last.
    std::vector<int> o;
    for (auto& key : juce::StringArray::fromTokens (xml->getStringAttribute ("order"), ",", ""))
        if (const int i = indexOf (key); i >= 0 && std::find (o.begin(), o.end(), i) == o.end())
            o.push_back (i);
    for (int i = 0; i < (int) units.size(); ++i)
        if (std::find (o.begin(), o.end(), i) == o.end())
            o.push_back (i);
    for (size_t i = 0; i < o.size(); ++i)
        order[i] = o[i];
    expandedUnit = juce::jmax (0, indexOf (xml->getStringAttribute ("expanded")));
    layoutChanged.sendChangeMessage();
}

juce::AudioProcessorEditor* RackProcessor::createEditor()
{
    return new RackEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new RackProcessor();
}
