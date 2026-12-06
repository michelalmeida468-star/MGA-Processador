#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ParamTable.h"

//==============================================================================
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
      apvts (*this, nullptr, "OptiPCx", createLayout())
{
}

bool OptiProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
        && l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void OptiProcessor::prepareToPlay (double sr, int)
{
    engine.prepare (sr);
    engine.setParams (readParams());
    setLatencySamples (engine.latency());
}

opx::Params OptiProcessor::readParams() const
{
    const auto& defs = opx::paramDefs();
    std::vector<float> v (defs.size());
    for (size_t i = 0; i < defs.size(); ++i)
        v[i] = apvts.getRawParameterValue (juce::String (defs[i].id))->load();
    return opx::buildParams (v);
}

void OptiProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    if (buffer.getNumChannels() < 2) return;
    engine.setParams (readParams());
    engine.process (buffer.getWritePointer (0), buffer.getWritePointer (1), buffer.getNumSamples());
}

//==============================================================================
int OptiProcessor::getNumPrograms() { return (int) opx::presets().size(); }
const juce::String OptiProcessor::getProgramName (int i)
{
    return U (opx::presets()[(size_t) juce::jlimit (0, getNumPrograms() - 1, i)].name);
}

void OptiProcessor::setCurrentProgram (int index)
{
    index = juce::jlimit (0, getNumPrograms() - 1, index);
    currentPreset = index;
    const auto vals = opx::presetValues (index);
    const auto& defs = opx::paramDefs();
    std::vector<float> cur (defs.size());
    for (size_t i = 0; i < defs.size(); ++i) cur[i] = apvts.getRawParameterValue (juce::String (defs[i].id))->load();
    tracker.markChanges (cur, vals);                       // destaca na interface o que a predefinicao mudou
    for (size_t i = 0; i < defs.size(); ++i)
        if (auto* prm = apvts.getParameter (juce::String (defs[i].id)))
            prm->setValueNotifyingHost (prm->convertTo0to1 (vals[i]));
}

void OptiProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}
void OptiProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* OptiProcessor::createEditor() { return new OptiEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new OptiProcessor(); }
