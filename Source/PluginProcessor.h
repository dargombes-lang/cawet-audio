#pragma once

#include <JuceHeader.h>
#include <array>
#include <vector>
#include <memory>
#include <atomic>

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
    static constexpr int numChannels = 16;
    static constexpr int numInsertSlots = 10;
    static constexpr int matrixSize = 20; // 20x20 TUSBAudio Midiplus 4 Pro OTG Matrix

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    juce::AudioProcessorValueTreeState apvts;

    // Level meter per channel strip & matriks 20x20
    std::array<std::atomic<float>, numChannels> channelLevels {};
    std::array<std::atomic<float>, matrixSize>  matrixRowLevels {};
    std::array<std::atomic<float>, matrixSize>  matrixColLevels {};

    // Matriks 20x20: [row (0..19)][col (0..19)] -> 1.0f (100% Hijau) atau 0.0f (0% Merah)
    std::array<std::array<std::atomic<float>, matrixSize>, matrixSize> routingMatrix {};
    std::array<std::atomic<float>, matrixSize> matrixOutGains {};

    void resetDefaultTUSBAudioMatrix();
    void toggleMatrixCell (int row, int col);
    void setMatrixOutputGain (int col, float linearGain);

    // VST3 Plugin Hosting & Insert Management
    juce::AudioPluginFormatManager formatManager;
    juce::KnownPluginList knownPlugins;

    void scanSystemVST3Plugins();
    void loadInsertPlugin (int channelIndex, int slotIndex, const juce::PluginDescription& desc);
    void removeInsertPlugin (int channelIndex, int slotIndex);
    juce::AudioPluginInstance* getInsertPlugin (int channelIndex, int slotIndex);
    juce::String getInsertSlotName (int channelIndex, int slotIndex) const;

    void configureMidiplus4ProOTG (juce::AudioDeviceManager* deviceManager);
    juce::String getActiveOutputDeviceName() const { return activeOutputDevice; }

    juce::CriticalSection insertLock;
    std::array<std::array<std::unique_ptr<juce::AudioPluginInstance>, numInsertSlots>, numChannels> insertSlots;

private:
    //==============================================================================
    struct ChannelEQ
    {
        juce::dsp::IIR::Filter<float> lowShelf;
        juce::dsp::IIR::Filter<float> lowMid;
        juce::dsp::IIR::Filter<float> highMid;
        juce::dsp::IIR::Filter<float> highShelf;
    };

    std::array<ChannelEQ, numChannels> channelEQs;
    double processorSampleRate = 44100.0;
    int processorBlockSize = 512;
    juce::String activeOutputDevice { "Midiplus Studio 4 Pro OTG" };

    void processChannelChain (int channelIndex, juce::AudioBuffer<float>& buffer);

    //==============================================================================
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GOMBESMixAudioProcessor)
};
