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
    void timerCallback() override { repaint (0, 0, getWidth(), opx::kUiTabY); }
    void showPage (int page);
    void paintBridge (juce::Graphics&);

    struct Ctl { int page; opx::UiItem item; juce::Component* control; juce::Label* label; };

    OptiProcessor& proc;
    juce::LookAndFeel_V4 laf;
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
    juce::TextButton prevBtn { "<" }, nextBtn { ">" };
};
