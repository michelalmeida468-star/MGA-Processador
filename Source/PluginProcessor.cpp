#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ParamTable.h"

juce::AudioProcessorValueTreeState::ParameterLayout OptiProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    for (const auto& d : opx::paramDefs())
    {
        const juce::ParameterID pid { juce::String (d.id), 1 };
        const juce::String name = U (d.name);
        if (d.kind == 0)
            l.add (std::make_unique<juce::AudioParameterFloat> (pid, name,
                   juce::NormalisableRange<float> (d.lo, d.hi, d.step, d.skew), d.def));
        else if (d.kind == 1)
            l.add (std::make_unique<juce::AudioParameterBool> (pid, name, d.def > 0.5f));
        else
        {
            juce::StringArray ch; for (auto& c : d.choices) ch.add (U (c));
            l.add (std::make_unique<juce::AudioParameterChoice> (pid, name, ch, (int) d.def));
        }
    }
    return l;
}

OptiProcessor::OptiProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "MGA Processador", createLayout())
{
    rawParameterValues.reserve (opx::paramDefs().size());
    for (const auto& def : opx::paramDefs())
        rawParameterValues.push_back (apvts.getRawParameterValue (juce::String (def.id)));
}

bool OptiProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
        && l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void OptiProcessor::prepareToPlay (double sr, int)
{
    engine.prepare (sr);
    cachedParamValues.resize (opx::paramDefs().size());
    engine.setParams (readParams (cachedParamValues));
    haveCachedParams.store (true, std::memory_order_release);
    setLatencySamples (engine.latency());
}

opx::Params OptiProcessor::readParams (std::vector<float>& values) const
{
    const auto& defs = opx::paramDefs();
    if (values.size() != defs.size()) values.resize (defs.size());
    for (size_t i = 0; i < defs.size(); ++i)
        values[i] = rawParameterValues[i]->load (std::memory_order_relaxed);
    return opx::buildParams (values);
}

void OptiProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int channels = buffer.getNumChannels();
    if (channels < 2) { buffer.clear(); return; }

    bool changed = ! haveCachedParams.load (std::memory_order_acquire);
    if (! presetUpdateInProgress.load (std::memory_order_acquire))
    {
        const auto& defs = opx::paramDefs();
        for (size_t i = 0; i < defs.size(); ++i)
        {
            const float v = rawParameterValues[i]->load (std::memory_order_relaxed);
            if (i >= cachedParamValues.size() || v != cachedParamValues[i]) changed = true;
        }
        if (presetUpdateInProgress.load (std::memory_order_acquire)) changed = false;
    }
    else changed = false;
    if (changed)
    {
        engine.setParams (readParams (cachedParamValues));
        haveCachedParams.store (true, std::memory_order_release);
    }
    engine.process (buffer.getWritePointer (0), buffer.getWritePointer (1), buffer.getNumSamples());
}

int OptiProcessor::getNumPrograms() { return (int) opx::presets().size(); }
const juce::String OptiProcessor::getProgramName (int i)
{
    return U (opx::presets()[(size_t) juce::jlimit (0, getNumPrograms() - 1, i)].name);
}

void OptiProcessor::setCurrentProgram (int index)
{
    index = juce::jlimit (0, getNumPrograms() - 1, index);
    currentPreset.store (index, std::memory_order_relaxed);
    const auto vals = opx::presetValues (index);
    const auto& defs = opx::paramDefs();
    std::vector<float> cur (defs.size());
    for (size_t i = 0; i < defs.size(); ++i)
        cur[i] = rawParameterValues[i]->load (std::memory_order_relaxed);
    tracker.markChanges (cur, vals);
    presetUpdateInProgress.store (true, std::memory_order_release);
    for (size_t i = 0; i < defs.size(); ++i)
        if (auto* prm = apvts.getParameter (juce::String (defs[i].id)))
            prm->setValueNotifyingHost (prm->convertTo0to1 (vals[i]));
    presetUpdateInProgress.store (false, std::memory_order_release);
}

void OptiProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("mgaCurrentPreset", currentPreset.load (std::memory_order_relaxed), nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void OptiProcessor::setStateInformation (const void* data, int size)
{
    if (data == nullptr || size <= 0) return;
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto restored = juce::ValueTree::fromXml (*xml);
            currentPreset.store (juce::jlimit (0, getNumPrograms() - 1,
                (int) restored.getProperty ("mgaCurrentPreset", 0)), std::memory_order_relaxed);
            apvts.replaceState (restored);
            haveCachedParams.store (false, std::memory_order_release);
        }
}

juce::AudioProcessorEditor* OptiProcessor::createEditor() { return new OptiEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new OptiProcessor(); }
