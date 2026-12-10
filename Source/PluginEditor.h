#pragma once

#include <JuceHeader.h>

class GOMBESMixAudioProcessor : public juce::AudioProcessor
{
public:
    static constexpr int numChannels = 16;
    static constexpr int numInsertSlots = 10;

    GOMBESMixAudioProcessor();
    ~GOMBESMixAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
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
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // Manajemen Scan & Insert 10 Slot VST3 per Channel
    void scanSystemVST3Plugins();
    bool loadInsertPlugin (int channelIndex, int slotIndex, int knownPluginIndex);
    void removeInsertPlugin (int channelIndex, int slotIndex);
    juce::AudioPluginInstance* getInsertPlugin (int channelIndex, int slotIndex) const;
    juce::String getInsertSlotName (int channelIndex, int slotIndex) const;

    juce::AudioPluginFormatManager formatManager;
    juce::KnownPluginList knownPlugins;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    juce::AudioProcessorValueTreeState apvts;
    std::array<std::atomic<float>, numChannels> channelLevels;

private:
    void updateChannelEQ (int ch, double sampleRate);
    void processChannelChain (int ch, juce::AudioBuffer<float>& stereoBuf);

    // 4-Band Parametric EQ per Channel (Low Shelf, Low-Mid Peak, High-Mid Peak, High Shelf)
    struct ChannelEQ
    {
        juce::dsp::IIR::Filter<float> b1L, b1R;
        juce::dsp::IIR::Filter<float> b2L, b2R;
        juce::dsp::IIR::Filter<float> b3L, b3R;
        juce::dsp::IIR::Filter<float> b4L, b4R;
    };

    std::array<ChannelEQ, numChannels> channelEQs;
    std::array<std::array<std::unique_ptr<juce::AudioPluginInstance>, numInsertSlots>, numChannels> insertSlots;
    juce::CriticalSection insertLock;

    juce::dsp::Reverb reverb;
    juce::dsp::Reverb::Parameters reverbParams;
    juce::AudioBuffer<float> delayBuffer;
    int delayWritePos = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GOMBESMixAudioProcessor)
};
