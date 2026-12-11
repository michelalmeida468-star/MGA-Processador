#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "ParamTable.h"

class OptiProcessor : public juce::AudioProcessor
{
public:
    OptiProcessor();
    ~OptiProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "MGA Processador"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentPreset.load (std::memory_order_relaxed); }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    opx::Engine engine;
    opx::ChangeTracker tracker;
    static juce::String U (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }
    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    opx::Params readParams (std::vector<float>& values) const;
    std::vector<float> cachedParamValues;
    std::vector<std::atomic<float>*> rawParameterValues;
    std::atomic<bool> haveCachedParams { false };
    std::atomic<bool> presetUpdateInProgress { false };
    std::atomic<int> currentPreset { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OptiProcessor)
};
