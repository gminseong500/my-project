#pragma once
#include "PluginProcessor.h"

class Grand88LookAndFeel : public juce::LookAndFeel_V4
{
public:
    Grand88LookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPos, float startAngle, float endAngle, juce::Slider&) override;
};

class Grand88AudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit Grand88AudioProcessorEditor (Grand88AudioProcessor&);
    ~Grand88AudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    Grand88AudioProcessor& proc;
    Grand88LookAndFeel lnf;

    static constexpr int numKnobs = 7;
    std::array<juce::Slider, numKnobs> knobs;
    std::array<juce::Label, numKnobs> labels;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> attachments;

    juce::ComboBox presetBox;
    juce::TextButton sustainButton { "Sustain" };
    juce::MidiKeyboardComponent keyboard;

    juce::String statusText;
    float meterLevel = 0.0f;
    bool keyboardFocused = false;
    juce::Rectangle<int> meterArea, statusArea, feltArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Grand88AudioProcessorEditor)
};
