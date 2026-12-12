#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "PianoEngine.h"

class Grand88AudioProcessor : public juce::AudioProcessor
{
public:
    Grand88AudioProcessor();
    ~Grand88AudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // shared with the editor
    juce::AudioProcessorValueTreeState apvts;
    juce::MidiKeyboardState keyboardState;
    std::atomic<bool> uiSustain { false };
    float getRenderProgress() const { return engine.renderProgress(); }
    bool  isSustainDown() const     { return sustainShown.load(); }
    float getLevel() const          { return level.load(); }
    int   getActiveVoices() const   { return voicesShown.load(); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void handleMidi (const juce::MidiMessage& m);
    void updateTone (float toneDb);

    grand88::PianoEngine engine;
    grand88::Biquad shelf[2], lowpass[2];
    float lastTone = 1000.0f;
    double sampleRate = 44100.0;

    juce::Reverb reverb;
    juce::AudioBuffer<float> wetBuffer;
    juce::SmoothedValue<float> masterGain, wetGain, dryGain;

    bool midiSustain = false;
    int currentProgram = 0;
    std::atomic<bool> sustainShown { false };
    std::atomic<float> level { 0.0f };
    std::atomic<int> voicesShown { 0 };

    std::atomic<float>* pVol   = nullptr;
    std::atomic<float>* pTone  = nullptr;
    std::atomic<float>* pRev   = nullptr;
    std::atomic<float>* pWidth = nullptr;
    std::atomic<float>* pRel   = nullptr;
    std::atomic<float>* pTouch = nullptr;
    std::atomic<float>* pTune  = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Grand88AudioProcessor)
};
