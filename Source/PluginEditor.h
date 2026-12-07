#pragma once
#include "PluginProcessor.h"
#include "TrioUi.h"

// Editor do VST3: mesma interface do VST2 (TrioUi), desenhada com juce::Graphics.
class OptiEditor : public juce::AudioProcessorEditor, private juce::Timer, private opx::UiHost
{
public:
    explicit OptiEditor (OptiProcessor&);
    ~OptiEditor() override { stopTimer(); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    void timerCallback() override { repaint(); }

    // ---- opx::UiHost ----
    float get (int i) override { return params[(size_t) i]->convertFrom0to1 (params[(size_t) i]->getValue()); }
    void set (int i, float v) override { params[(size_t) i]->setValueNotifyingHost (params[(size_t) i]->convertTo0to1 (v)); }
    void gesture (int i, bool begin) override { if (begin) params[(size_t) i]->beginChangeGesture(); else params[(size_t) i]->endChangeGesture(); }
    int program() override { return proc.getCurrentProgram(); }
    void setProgram (int i) override { proc.setCurrentProgram (i); }
    const opx::Meters& meters() override { return proc.engine.meters; }
    const opx::ChangeTracker& changes() override { return proc.tracker; }
    const opx::Analyzer& analyzer() override { return proc.engine.analyzer; }
    double sampleRate() override { return proc.engine.sampleRate(); }
    int latency() override { return proc.getLatencySamples(); }
    std::string formatName() override { return "VST3"; }

    OptiProcessor& proc;
    std::vector<juce::RangedAudioParameter*> params;
    std::unique_ptr<opx::TrioUi> ui;
};
