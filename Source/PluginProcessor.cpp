#include "PluginProcessor.h"
#include "PluginEditor.h"

GOMBESMixAudioProcessor::GOMBESMixAudioProcessor()
    : AudioProcessor (BusesProperties()
                      .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                      .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
{
   formatManager.addFormat (std::make_unique<juce::VST3PluginFormat>()); 

    for (auto& lvl : channelLevels)
        lvl.store (0.0f);
}

GOMBESMixAudioProcessor::~GOMBESMixAudioProcessor()
{
    const juce::ScopedLock sl (insertLock);
    for (auto& chSlots : insertSlots)
        for (auto& slot : chSlots)
            slot.reset();
}

juce::AudioProcessorValueTreeState::ParameterLayout GOMBESMixAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    for (int i = 0; i < numChannels; ++i)
    {
        auto idStr = juce::String (i + 1);

        params.push_back (std::make_unique<juce::AudioParameterInt>   (juce::ParameterID { "in_" + idStr, 1 },    "Input " + idStr,  1, 11, i < 4 ? (i + 1) : 11));
        params.push_back (std::make_unique<juce::AudioParameterInt>   (juce::ParameterID { "out_" + idStr, 1 },   "Output " + idStr, 1, 9,  1));
        params.push_back (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "gain_" + idStr, 1 },  "Gain " + idStr,   juce::NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "pan_" + idStr, 1 },   "Pan " + idStr,    juce::NormalisableRange<float> (-1.0f, 1.0f, 0.01f),  0.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "fader_" + idStr, 1 }, "Fader " + idStr,  juce::NormalisableRange<float> (0.0f, 1.5f, 0.001f),   1.0f));
        params.push_back (std::make_unique<juce::AudioParameterBool>  (juce::ParameterID { "solo_" + idStr, 1 },  "Solo " + idStr,   false));
        params.push_back (std::make_unique<juce::AudioParameterBool>  (juce::ParameterID { "mute_" + idStr, 1 },  "Mute " + idStr,   false));

        params.push_back (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "fx1_" + idStr, 1 },   "FX1 " + idStr,    0.0f, 1.0f, 0.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "fx2_" + idStr, 1 },   "FX2 " + idStr,    0.0f, 1.0f, 0.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "fx3_" + idStr, 1 },   "FX3 " + idStr,    0.0f, 1.0f, 0.0f));
        params.push_back (std::make_unique<juce::AudioParameterBool>  (juce::ParameterID { "eq_on_" + idStr, 1 }, "EQ On " + idStr,  false));

        const float defaultFreqs[4] = { 100.0f, 500.0f, 2500.0f, 8000.0f };
        for (int b = 0; b < 4; ++b)
        {
            auto bNum = juce::String (b + 1);
            params.push_back (std::make_unique<juce::AudioParameterFloat> (
                juce::ParameterID { "eq" + bNum + "_g_" + idStr, 1 }, "EQ" + bNum + " Gain " + idStr,
                juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f), 0.0f));
            params.push_back (std::make_unique<juce::AudioParameterFloat> (
                juce::ParameterID { "eq" + bNum + "_f_" + idStr, 1 }, "EQ" + bNum + " Freq " + idStr,
                juce::NormalisableRange<float> (20.0f, 20000.0f, 1.0f, 0.3f), defaultFreqs[b]));
        }
    }

    return { params.begin(), params.end() };
}

const juce::String GOMBESMixAudioProcessor::getName() const { return JucePlugin_Name; }
bool GOMBESMixAudioProcessor::acceptsMidi() const { return false; }
bool GOMBESMixAudioProcessor::producesMidi() const { return false; }
bool GOMBESMixAudioProcessor::isMidiEffect() const { return false; }
double GOMBESMixAudioProcessor::getTailLengthSeconds() const { return 0.0; }
int GOMBESMixAudioProcessor::getNumPrograms() { return 1; }
int GOMBESMixAudioProcessor::getCurrentProgram() { return 0; }
void GOMBESMixAudioProcessor::setCurrentProgram (int) {}
const juce::String GOMBESMixAudioProcessor::getProgramName (int) { return {}; }
void GOMBESMixAudioProcessor::changeProgramName (int, const juce::String&) {}

void GOMBESMixAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    processorSampleRate = sampleRate;
    processorBlockSize = samplesPerBlock;

    juce::dsp::ProcessSpec spec { sampleRate, static_cast<juce::uint32> (samplesPerBlock), 2 };
    for (auto& eq : channelEQs)
    {
        eq.lowShelf.prepare (spec);
        eq.lowMid.prepare (spec);
        eq.highMid.prepare (spec);
        eq.highShelf.prepare (spec);
    }

    const juce::ScopedLock sl (insertLock);
    for (auto& chSlots : insertSlots)
    {
        for (auto& slot : chSlots)
        {
            if (slot != nullptr)
                slot->prepareToPlay (sampleRate, samplesPerBlock);
        }
    }
}

void GOMBESMixAudioProcessor::releaseResources()
{
    const juce::ScopedLock sl (insertLock);
    for (auto& chSlots : insertSlots)
    {
        for (auto& slot : chSlots)
        {
            if (slot != nullptr)
                slot->releaseResources();
        }
    }
}

#ifndef JucePlugin_PreferredChannelConfigurations
bool GOMBESMixAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono()
     && layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

    return true;
}
#endif

void GOMBESMixAudioProcessor::scanSystemVST3Plugins()
{
    juce::VST3PluginFormat vst3Format;
    auto defaultPaths = vst3Format.getDefaultLocationsToSearch();
    juce::PluginDirectoryScanner scanner (knownPlugins, vst3Format, defaultPaths, true, juce::File());

    juce::String pluginBeingScanned;
    while (scanner.scanNextFile (true, pluginBeingScanned)) {}
}

void GOMBESMixAudioProcessor::loadInsertPlugin (int channelIndex, int slotIndex, const juce::PluginDescription& desc)
{
    if (! juce::isPositiveAndBelow (channelIndex, numChannels)
     || ! juce::isPositiveAndBelow (slotIndex, numInsertSlots))
        return;

    juce::String errorMessage;
    auto instance = formatManager.createPluginInstance (desc, processorSampleRate, processorBlockSize, errorMessage);

    if (instance != nullptr)
    {
        instance->prepareToPlay (processorSampleRate, processorBlockSize);
        const juce::ScopedLock sl (insertLock);
        insertSlots[channelIndex][slotIndex] = std::move (instance);
    }
}

void GOMBESMixAudioProcessor::removeInsertPlugin (int channelIndex, int slotIndex)
{
    if (! juce::isPositiveAndBelow (channelIndex, numChannels)
     || ! juce::isPositiveAndBelow (slotIndex, numInsertSlots))
        return;

    const juce::ScopedLock sl (insertLock);
    insertSlots[channelIndex][slotIndex].reset();
}

juce::AudioPluginInstance* GOMBESMixAudioProcessor::getInsertPlugin (int channelIndex, int slotIndex)
{
    if (! juce::isPositiveAndBelow (channelIndex, numChannels)
     || ! juce::isPositiveAndBelow (slotIndex, numInsertSlots))
        return nullptr;

    const juce::ScopedLock sl (insertLock);
    return insertSlots[channelIndex][slotIndex].get();
}

juce::String GOMBESMixAudioProcessor::getInsertSlotName (int channelIndex, int slotIndex) const
{
    if (! juce::isPositiveAndBelow (channelIndex, numChannels)
     || ! juce::isPositiveAndBelow (slotIndex, numInsertSlots))
        return "Empty";

    const juce::ScopedLock sl (insertLock);
    if (auto* plug = insertSlots[channelIndex][slotIndex].get())
        return plug->getName();

    return "Empty";
}

void GOMBESMixAudioProcessor::processChannelChain (int channelIndex, juce::AudioBuffer<float>& buffer)
{
    auto idStr = juce::String (channelIndex + 1);
    float gainDb = apvts.getRawParameterValue ("gain_" + idStr)->load();
    float pan    = apvts.getRawParameterValue ("pan_"  + idStr)->load();
    float fader  = apvts.getRawParameterValue ("fader_" + idStr)->load();
    bool muted   = apvts.getRawParameterValue ("mute_" + idStr)->load() > 0.5f;

    if (muted)
    {
        buffer.clear();
        channelLevels[channelIndex].store (0.0f);
        return;
    }

    float inputGain = juce::Decibels::decibelsToGain (gainDb);
    buffer.applyGain (inputGain);

    // Proses 4-Band EQ jika aktif
    if (apvts.getRawParameterValue ("eq_on_" + idStr)->load() > 0.5f)
    {
        auto& eq = channelEQs[channelIndex];
        double sr = getSampleRate() > 0.0 ? getSampleRate() : processorSampleRate;

        float g1 = juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("eq1_g_" + idStr)->load());
        float f1 = apvts.getRawParameterValue ("eq1_f_" + idStr)->load();
        *eq.lowShelf.coefficients = *juce::dsp::IIR::Coefficients<float>::makeLowShelf (sr, f1, 0.707f, g1);

        float g2 = juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("eq2_g_" + idStr)->load());
        float f2 = apvts.getRawParameterValue ("eq2_f_" + idStr)->load();
        *eq.lowMid.coefficients = *juce::dsp::IIR::Coefficients<float>::makePeakFilter (sr, f2, 1.0f, g2);

        float g3 = juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("eq3_g_" + idStr)->load());
        float f3 = apvts.getRawParameterValue ("eq3_f_" + idStr)->load();
        *eq.highMid.coefficients = *juce::dsp::IIR::Coefficients<float>::makePeakFilter (sr, f3, 1.0f, g3);

        float g4 = juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("eq4_g_" + idStr)->load());
        float f4 = apvts.getRawParameterValue ("eq4_f_" + idStr)->load();
        *eq.highShelf.coefficients = *juce::dsp::IIR::Coefficients<float>::makeHighShelf (sr, f4, 0.707f, g4);

        juce::dsp::AudioBlock<float> block (buffer);
        juce::dsp::ProcessContextReplacing<float> context (block);
        eq.lowShelf.process (context);
        eq.lowMid.process (context);
        eq.highMid.process (context);
        eq.highShelf.process (context);
    }

    // Proses 10 Slot Insert VST3
    {
        juce::MidiBuffer emptyMidi;
        const juce::ScopedTryLock stl (insertLock);
        if (stl.isLocked())
        {
            for (auto& slot : insertSlots[channelIndex])
            {
                if (slot != nullptr)
                    slot->processBlock (buffer, emptyMidi);
            }
        }
    }

    // Terapkan Pan & Fader
    if (buffer.getNumChannels() >= 2)
    {
        float leftGain  = fader * std::cos ((pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f);
        float rightGain = fader * std::sin ((pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f);
        buffer.applyGain (0, 0, buffer.getNumSamples(), leftGain);
        buffer.applyGain (1, 0, buffer.getNumSamples(), rightGain);
    }
    else
    {
        buffer.applyGain (fader);
    }

    float peak = buffer.getMagnitude (0, buffer.getNumSamples());
    channelLevels[channelIndex].store (peak);
}

void GOMBESMixAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    auto totalNumInputChannels  = getTotalNumInputChannels();
    auto totalNumOutputChannels = getTotalNumOutputChannels();
    const int numSamples = buffer.getNumSamples();

    for (auto i = totalNumInputChannels; i < totalNumOutputChannels; ++i)
        buffer.clear (i, 0, numSamples);

    juce::AudioBuffer<float> mixOut (2, numSamples);
    mixOut.clear();

    bool anySolo = false;
    for (int i = 0; i < 15; ++i)
    {
        if (apvts.getRawParameterValue ("solo_" + juce::String (i + 1))->load() > 0.5f)
        {
            anySolo = true;
            break;
        }
    }

    juce::AudioBuffer<float> chBuf (2, numSamples);
    for (int ch = 0; ch < 15; ++ch)
    {
        auto idStr = juce::String (ch + 1);
        int inMode = static_cast<int> (apvts.getRawParameterValue ("in_" + idStr)->load());
        bool isSolo = apvts.getRawParameterValue ("solo_" + idStr)->load() > 0.5f;

        if (inMode == 11 || (anySolo && ! isSolo))
        {
            channelLevels[ch].store (0.0f);
            continue;
        }

        chBuf.clear();
        if (totalNumInputChannels > 0)
        {
            int srcCh = (inMode - 1) % totalNumInputChannels;
            chBuf.copyFrom (0, 0, buffer, srcCh, 0, numSamples);
            int srcChR = (totalNumInputChannels > 1 && inMode >= 5) ? ((srcCh + 1) % totalNumInputChannels) : srcCh;
            chBuf.copyFrom (1, 0, buffer, srcChR, 0, numSamples);
        }

        processChannelChain (ch, chBuf);

        mixOut.addFrom (0, 0, chBuf, 0, 0, numSamples);
        mixOut.addFrom (1, 0, chBuf, 1, 0, numSamples);
    }

    // Master Channel (index 15 / CH 16)
    processChannelChain (15, mixOut);

    if (totalNumOutputChannels >= 2)
    {
        buffer.copyFrom (0, 0, mixOut, 0, 0, numSamples);
        buffer.copyFrom (1, 0, mixOut, 1, 0, numSamples);
    }
    else if (totalNumOutputChannels == 1)
    {
        buffer.copyFrom (0, 0, mixOut, 0, 0, numSamples);
    }
}

bool GOMBESMixAudioProcessor::hasEditor() const { return true; }

juce::AudioProcessorEditor* GOMBESMixAudioProcessor::createEditor()
{
    return new GOMBESMixAudioProcessorEditor (*this);
}

void GOMBESMixAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void GOMBESMixAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*xmlState));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new GOMBESMixAudioProcessor();
}
