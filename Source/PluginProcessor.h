#pragma once

#include <JuceHeader.h>
#include <array>
#include <vector>
#include <memory>

class GOMBESMixAudioProcessor : public juce::AudioProcessor
{
public:
    GOMBESMixAudioProcessor();
    ~GOMBESMixAudioProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

   #ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
   #endif

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    //==============================================================================
    const juce::String getName() const override;

    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    //==============================================================================
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    //==============================================================================
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==============================================================================
    // Parameter & Insert Management
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    juce::AudioProcessorValueTreeState apvts;

    static constexpr int numChannels = 8;      // Sesuaikan jika jumlah channel berbeda
    static constexpr int numInsertSlots = 4;   // Sesuaikan dengan jumlah slot insert di PluginProcessor.cpp

    juce::CriticalSection insertLock;
    std::array<std::array<std::unique_ptr<juce::AudioPluginInstance>, numInsertSlots>, numChannels> insertSlots;

private:
    //==============================================================================
    // Struktur EQ per channel (sesuaikan jumlah band jika berbeda)
    struct ChannelEQ
    {
        juce::dsp::IIR::Filter<float> lowShelf;
        juce::dsp::IIR::Filter<float> lowMid;
        juce::dsp::IIR::Filter<float> highMid;
        juce::dsp::IIR::Filter<float> highShelf;
    };

    std::array<ChannelEQ, numChannels> channelEQs;

    // Fungsi pemrosesan per channel (sesuaikan parameter dengan definisi di PluginProcessor.cpp)
    void processChannelChain (int channelIndex, juce::AudioBuffer<float>& buffer);

    //==============================================================================
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GOMBESMixAudioProcessor)
};
