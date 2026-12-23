#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>

class GOMBESMixAudioProcessor final : public juce::AudioProcessor
{
public:
    static constexpr int kNumEqBands = 32;
    static constexpr int kMatrixSize = 12;
    static constexpr std::array<float, kNumEqBands> kIsoFreqs {
        16.0f, 20.0f, 25.0f, 31.5f, 40.0f, 50.0f, 63.0f, 80.0f,
        100.0f, 125.0f, 160.0f, 200.0f, 250.0f, 315.0f, 400.0f, 500.0f,
        630.0f, 800.0f, 1000.0f, 1250.0f, 1600.0f, 2000.0f, 2500.0f, 3150.0f,
        4000.0f, 5000.0f, 6300.0f, 8000.0f, 10000.0f, 12500.0f, 16000.0f, 20000.0f
    };

    GOMBESMixAudioProcessor();
    ~GOMBESMixAudioProcessor() override;

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    void setEqBandGain(int bandIndex, float gainDb);
    void setEqBandQ(int bandIndex, float qVal);
    void setEqBandMute(int bandIndex, bool muted);
    void setFinalMaster(float db, bool muted);
    void setTestToneActive(bool active);
    void applyAsioRoutingFromUi(const juce::String& inputId, const juce::String& outputId, const juce::String& channelMode);
    void setMicChannelState(int ch, bool active, float gainDb, bool pad, int monoMode);
    juce::var getUiTelemetry() const;

private:
    using FilterBand = juce::dsp::ProcessorDuplicator<
        juce::dsp::IIR::Filter<float>,
        juce::dsp::IIR::Coefficients<float>>;

    void updateEqFilters();

    double currentSampleRate = 48000.0;
    int currentBlockSize = 512;

    juce::OwnedArray<FilterBand> eqFilters;
    std::array<std::atomic<float>, kNumEqBands> bandGainsDb{};
    std::array<std::atomic<float>, kNumEqBands> bandQs{};
    std::array<std::atomic<bool>, kNumEqBands> bandMutes{};
    std::array<std::array<float, kMatrixSize>, kMatrixSize> routingMatrix{};

    std::atomic<int> activeInputPair{ 0 };
    std::atomic<int> activeOutputPair{ 0 };
    std::atomic<int> channelModeId{ 0 };
    std::atomic<float> finalMasterDb{ 0.0f };
    std::atomic<bool> finalMasterMuted{ false };
    std::atomic<bool> testToneEnabled{ false };
    double testTonePhase = 0.0;

    std::atomic<float> lastInRmsDb{ -100.0f };
    std::atomic<float> lastOutRmsDb{ -100.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GOMBESMixAudioProcessor)
};
