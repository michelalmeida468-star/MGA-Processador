#pragma once
#include "PluginProcessor.h"
#include "ParamTable.h"

class OptiEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit OptiEditor (OptiProcessor&);
    ~OptiEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void showPage (int page);
    void paintBridge (juce::Graphics&);
    void paintAnalyzer (juce::Graphics&);

    struct Ctl { int page; opx::UiItem item; juce::Component* control; juce::Label* label; };

    OptiProcessor& proc;
    struct OptiLaf : juce::LookAndFeel_V4 { juce::Font getTextButtonFont (juce::TextButton&, int) override { return juce::Font (juce::FontOptions (12.0f)); } };
    OptiLaf laf;
    opx::AnalyzerView view;
    int currentPage = 0;
    std::vector<Ctl> ctls;
    juce::OwnedArray<juce::Label> labels;
    juce::OwnedArray<juce::Slider> sliders;
    juce::OwnedArray<juce::ToggleButton> buttons;
    juce::OwnedArray<juce::ComboBox> combos;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> sAtt;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> bAtt;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> cAtt;
    juce::OwnedArray<juce::TextButton> tabs;
    juce::ComboBox presetBox;
    juce::TextButton prevBtn { "<" }, nextBtn { ">" }, bypassBtn;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAtt;
};
