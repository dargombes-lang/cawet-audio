#include "PluginProcessor.h"
#include "PluginEditor.h"

constexpr std::array<float, GOMBESMixAudioProcessor::kNumEqBands> GOMBESMixAudioProcessor::kIsoFreqs;

GOMBESMixAudioProcessor::GOMBESMixAudioProcessor()
    : AudioProcessor(BusesProperties()
          .withInput("DiscreteIn",  juce::AudioChannelSet::discreteChannels(kMatrixSize), true)
          .withOutput("DiscreteOut", juce::AudioChannelSet::discreteChannels(kMatrixSize), true))
{
    for (int i = 0; i < kNumEqBands; ++i)
    {
        bandGainsDb[i].store(0.0f);
        bandQs[i].store(4.32f);
        bandMutes[i].store(false);
    }

    for (auto& row : routingMatrix)
        row.fill(0.0f);

    // Default routing 1/2 -> 1/2
    routingMatrix[0][0] = 1.0f;
    routingMatrix[1][1] = 1.0f;
}

GOMBESMixAudioProcessor::~GOMBESMixAudioProcessor() = default;

bool GOMBESMixAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto& mainIn  = layouts.getMainInputChannelSet();
    const auto& mainOut = layouts.getMainOutputChannelSet();
    return !mainIn.isDisabled() && mainIn == mainOut;
}

void GOMBESMixAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    currentBlockSize = samplesPerBlock;

    juce::dsp::ProcessSpec spec{ sampleRate, static_cast<juce::uint32>(samplesPerBlock), 2 };
    eqFilters.clear();

    for (int i = 0; i < kNumEqBands; ++i)
    {
        auto* filter = eqFilters.add(new FilterBand());
        filter->prepare(spec);
    }

    updateEqFilters();
}

void GOMBESMixAudioProcessor::releaseResources()
{
    eqFilters.clear();
}

void GOMBESMixAudioProcessor::updateEqFilters()
{
    if (currentSampleRate <= 0.0 || eqFilters.size() != kNumEqBands)
        return;

    for (int i = 0; i < kNumEqBands; ++i)
    {
        const float freq = juce::jlimit(16.0f, static_cast<float>(currentSampleRate * 0.45), kIsoFreqs[static_cast<size_t>(i)]);
        const float q    = juce::jlimit(0.5f, 12.0f, bandQs[i].load());
        const float gain = bandMutes[i].load() ? 0.0f : bandGainsDb[i].load();
        const float lin  = juce::Decibels::decibelsToGain(gain, -60.0f);

        *eqFilters[i]->state = *juce::dsp::IIR::Coefficients<float>::makePeakFilter(
            currentSampleRate, freq, q, lin);
    }
}

void GOMBESMixAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int totalCh = buffer.getNumChannels();
    const int numSamples = buffer.getNumSamples();
    if (totalCh < 2 || numSamples == 0)
        return;

    updateEqFilters();

    const int inBase  = juce::jlimit(0, juce::jmax(0, totalCh - 2), activeInputPair.load() * 2);
    const int outBase = juce::jlimit(0, juce::jmax(0, totalCh - 2), activeOutputPair.load() * 2);

    juce::AudioBuffer<float> stereoBus(2, numSamples);
    stereoBus.copyFrom(0, 0, buffer, inBase, 0, numSamples);
    stereoBus.copyFrom(1, 0, buffer, juce::jlimit(0, totalCh - 1, inBase + 1), 0, numSamples);

    const float inRms = 0.5f * (stereoBus.getRMSLevel(0, 0, numSamples) + stereoBus.getRMSLevel(1, 0, numSamples));
    lastInRmsDb.store(juce::Decibels::gainToDecibels(inRms, -100.0f));

    juce::dsp::AudioBlock<float> block(stereoBus);
    juce::dsp::ProcessContextReplacing<float> ctx(block);

    for (auto* filter : eqFilters)
        filter->process(ctx);

    const float masterGain = finalMasterMuted.load()
        ? 0.0f
        : juce::Decibels::decibelsToGain(finalMasterDb.load(), -60.0f);

    const int mode = channelModeId.load();
    if (mode == 1) // Mono Sum
    {
        for (int s = 0; s < numSamples; ++s)
        {
            const float avg = 0.5f * (stereoBus.getSample(0, s) + stereoBus.getSample(1, s)) * masterGain;
            stereoBus.setSample(0, s, avg);
            stereoBus.setSample(1, s, avg);
        }
    }
    else if (mode == 2) // Left Only
    {
        stereoBus.copyFrom(1, 0, stereoBus, 0, 0, numSamples);
        stereoBus.applyGain(masterGain);
    }
    else if (mode == 3) // Right Only
    {
        stereoBus.copyFrom(0, 0, stereoBus, 1, 0, numSamples);
        stereoBus.applyGain(masterGain);
    }
    else
    {
        stereoBus.applyGain(masterGain);
    }

    const float outRms = 0.5f * (stereoBus.getRMSLevel(0, 0, numSamples) + stereoBus.getRMSLevel(1, 0, numSamples));
    lastOutRmsDb.store(juce::Decibels::gainToDecibels(outRms, -100.0f));

    buffer.clear();
    buffer.copyFrom(outBase, 0, stereoBus, 0, 0, numSamples);
    if (outBase + 1 < totalCh)
        buffer.copyFrom(outBase + 1, 0, stereoBus, 1, 0, numSamples);
}

juce::AudioProcessorEditor* GOMBESMixAudioProcessor::createEditor()
{
    return new GOMBESMixAudioProcessorEditor(*this);
}

void GOMBESMixAudioProcessor::setEqBandGain(int bandIndex, float gainDb)
{
    if (bandIndex >= 0 && bandIndex < kNumEqBands)
        bandGainsDb[bandIndex].store(juce::jlimit(-18.0f, 18.0f, gainDb));
}

void GOMBESMixAudioProcessor::setEqBandQ(int bandIndex, float qVal)
{
    if (bandIndex >= 0 && bandIndex < kNumEqBands)
        bandQs[bandIndex].store(juce::jlimit(0.5f, 12.0f, qVal));
}

void GOMBESMixAudioProcessor::setEqBandMute(int bandIndex, bool muted)
{
    if (bandIndex >= 0 && bandIndex < kNumEqBands)
        bandMutes[bandIndex].store(muted);
}

void GOMBESMixAudioProcessor::setFinalMaster(float db, bool muted)
{
    finalMasterDb.store(juce::jlimit(-60.0f, 18.0f, db));
    finalMasterMuted.store(muted);
}

void GOMBESMixAudioProcessor::applyAsioRoutingFromUi(const juce::String& inputId,
                                                    const juce::String& outputId,
                                                    const juce::String& channelMode)
{
    if (outputId.containsIgnoreCase("11/12"))      activeOutputPair.store(5);
    else if (outputId.containsIgnoreCase("9/10")) activeOutputPair.store(4);
    else if (outputId.containsIgnoreCase("7/8"))  activeOutputPair.store(3);
    else if (outputId.containsIgnoreCase("5/6"))  activeOutputPair.store(2);
    else if (outputId.containsIgnoreCase("3/4"))  activeOutputPair.store(1);
    else                                          activeOutputPair.store(0);

    if (inputId.containsIgnoreCase("3/4"))      activeInputPair.store(1);
    else if (inputId.containsIgnoreCase("5/6")) activeInputPair.store(2);
    else                                        activeInputPair.store(0);

    if (channelMode == "mono")        channelModeId.store(1);
    else if (channelMode == "left")   channelModeId.store(2);
    else if (channelMode == "right")  channelModeId.store(3);
    else                              channelModeId.store(0);
}

void GOMBESMixAudioProcessor::setMicChannelState(int, bool, float, bool, int)
{
    // Sambungkan ke bus mic terpisah di prosesor ASIO sesuai kebutuhan channel
}

juce::var GOMBESMixAudioProcessor::getUiTelemetry() const
{
    auto* obj = new juce::DynamicObject();
    obj->setProperty("inDb", lastInRmsDb.load());
    obj->setProperty("outDb", lastOutRmsDb.load());
    obj->setProperty("sampleRate", currentSampleRate);
    return juce::var(obj);
}

void GOMBESMixAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    juce::ValueTree state("GOMBESMixState");
    state.setProperty("masterDb", finalMasterDb.load(), nullptr);
    state.setProperty("masterMuted", finalMasterMuted.load(), nullptr);

    juce::MemoryOutputStream stream(destData, false);
    state.writeToStream(stream);
}

void GOMBESMixAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    auto state = juce::ValueTree::readFromData(data, static_cast<size_t>(sizeInBytes));
    if (state.isValid())
    {
        finalMasterDb.store(static_cast<float>(state.getProperty("masterDb", 0.0)));
        finalMasterMuted.store(static_cast<bool>(state.getProperty("masterMuted", false)));
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new GOMBESMixAudioProcessor();
}
