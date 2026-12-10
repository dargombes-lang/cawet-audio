
#pragma once
#include <JuceHeader.h>
#include <array>
#include <atomic>

class GOMBESMixAudioProcessor : public juce::AudioProcessor
{
public:
    static constexpr int numChannels = 16;

    GOMBESMixAudioProcessor();
    ~GOMBESMixAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    std::array<std::atomic<float>, numChannels> channelLevels {};

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    std::array<juce::dsp::IIR::Filter<float>, numChannels> lowEqL, lowEqR, highEqL, highEqR;
    juce::dsp::Reverb reverb;
    juce::dsp::Reverb::Parameters reverbParams;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GOMBESMixAudioProcessor)
};
