#include "PluginProcessor.h"
#include "PluginEditor.h"

GOMBESMixAudioProcessor::GOMBESMixAudioProcessor()
    : AudioProcessor (BusesProperties()
                      .withInput  ("Input",  juce::AudioChannelSet::discreteChannels (20), true)
                      .withOutput ("Output", juce::AudioChannelSet::discreteChannels (20), true)),
      apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
{
    formatManager.addFormat (std::make_unique<juce::VST3PluginFormat>());

    for (auto& lvl : channelLevels)   lvl.store (0.0f);
    for (auto& lvl : matrixRowLevels) lvl.store (0.0f);
    for (auto& lvl : matrixColLevels) lvl.store (0.0f);

    resetDefaultTUSBAudioMatrix();
}

GOMBESMixAudioProcessor::~GOMBESMixAudioProcessor()
{
    const juce::ScopedLock sl (insertLock);
    for (auto& chSlots : insertSlots)
        for (auto& slot : chSlots)
            slot.reset();
}

void GOMBESMixAudioProcessor::resetDefaultTUSBAudioMatrix()
{
    for (int r = 0; r < matrixSize; ++r)
    {
        matrixOutGains[r].store (1.0f);
        for (int c = 0; c < matrixSize; ++c)
            routingMatrix[r][c].store (0.0f);
    }

    // Pemetaan diagonal & loopback persis seperti TUSBAudio Mixer Control Midiplus 4 Pro OTG:
    // Row 0..3 (App Playback 1..4) -> Col 0..3 (Device Output 1..4)
    for (int i = 0; i < 4; ++i)
        routingMatrix[i][i].store (1.0f);

    // Row 4..7 (Device Input 1..4) -> Col 4..7 (App Recording 1..4)
    for (int i = 4; i < 8; ++i)
        routingMatrix[i][i].store (1.0f);

    // Row 8..9 (Virtual Playback 1..2) -> Col 14..15 (Virtual Recording 7..8)
    routingMatrix[8][14].store (1.0f);
    routingMatrix[9][15].store (1.0f);

    // Row 10..11 (Virtual Playback 3..4) -> Col 0..1 (Device Output 1..2) & Col 16..17 (Virtual Rec 9..10)
    routingMatrix[10][0].store (1.0f);
    routingMatrix[11][1].store (1.0f);
    routingMatrix[10][16].store (1.0f);
    routingMatrix[11][17].store (1.0f);

    // Row 12..13 (Virtual Playback 5..6) -> Col 18..19 (Virtual Recording 11..12)
    routingMatrix[12][18].store (1.0f);
    routingMatrix[13][19].store (1.0f);

    // Row 14..15 (Virtual Playback 7..8) -> Col 0..1 (Device Output 1..2) & Col 8..9 (Virtual Rec 1..2)
    routingMatrix[14][0].store (1.0f);
    routingMatrix[15][1].store (1.0f);
    routingMatrix[14][8].store (1.0f);
    routingMatrix[15][9].store (1.0f);

    // Row 16..19 (Virtual Playback 9..12) -> Col 10..13 (Virtual Recording 3..6)
    for (int i = 0; i < 4; ++i)
        routingMatrix[16 + i][10 + i].store (1.0f);
}

void GOMBESMixAudioProcessor::toggleMatrixCell (int row, int col)
{
    if (juce::isPositiveAndBelow (row, matrixSize) && juce::isPositiveAndBelow (col, matrixSize))
    {
        float cur = routingMatrix[row][col].load();
        routingMatrix[row][col].store (cur > 0.5f ? 0.0f : 1.0f);
    }
}

void GOMBESMixAudioProcessor::setMatrixOutputGain (int col, float linearGain)
{
    if (juce::isPositiveAndBelow (col, matrixSize))
        matrixOutGains[col].store (juce::jlimit (0.0f, 1.5f, linearGain));
}

juce::AudioProcessorValueTreeState::ParameterLayout GOMBESMixAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    for (int i = 0; i < numChannels; ++i)
    {
        auto idStr = juce::String (i + 1);

        // Input Mapping sesuai TUSBAudio Midiplus 4 Pro OTG:
        // 1..4: Device Input 1..4 (Analog Mono)
        // 5..6: Device Input 1+2 / 3+4 (Analog Stereo)
        // 7: App Playback 1+2 (DAW)
        // 8: Virtual Playback 1+2 (PC System)
        // 9: Virtual Playback 3+4 (OTG / Stream)
        // 10: Virtual Playback 7+8 (Loopback)
        // 11: OFF
        int defaultIn = 11;
        if (i == 0) defaultIn = 1;       // CH 01 -> Device Input 1 (Vokal)
        else if (i == 1) defaultIn = 2;  // CH 02 -> Device Input 2 (Inst)
        else if (i == 2) defaultIn = 7;  // CH 03 -> App Playback 1+2
        else if (i == 3) defaultIn = 8;  // CH 04 -> Virtual Playback 1+2 (OTG/PC)

        int defaultOut = 1;
        if (i == 0) defaultOut = 2;
        else if (i == 2 || i == 3) defaultOut = 3;

        params.push_back (std::make_unique<juce::AudioParameterInt>   (juce::ParameterID { "in_" + idStr, 1 },    "Input " + idStr,  1, 11, defaultIn));
        params.push_back (std::make_unique<juce::AudioParameterInt>   (juce::ParameterID { "out_" + idStr, 1 },   "Output " + idStr, 1, 9,  defaultOut));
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
    if (layouts.getMainOutputChannelSet().isDisabled())
        return false;

    return true;
}
#endif

void GOMBESMixAudioProcessor::configureMidiplus4ProOTG (juce::AudioDeviceManager* deviceManager)
{
    if (deviceManager == nullptr)
        return;

    auto setup = deviceManager->getAudioDeviceSetup();

    for (auto* type : deviceManager->getAvailableDeviceTypes())
    {
        type->scanForDevices();
        auto outNames = type->getDeviceNames (false);
        for (const auto& name : outNames)
        {
            if (name.containsIgnoreCase ("Midiplus") || name.containsIgnoreCase ("Studio 4") || name.containsIgnoreCase ("TUSBAudio"))
            {
                deviceManager->setCurrentAudioDeviceType (type->getTypeName(), true);
                setup.outputDeviceName = name;
                activeOutputDevice = name;
                break;
            }
        }
    }

    setup.useDefaultInputChannels = false;
    setup.useDefaultOutputChannels = false;
    setup.inputChannels.setRange (0, matrixSize, true);
    setup.outputChannels.setRange (0, matrixSize, true);

    deviceManager->setAudioDeviceSetup (setup, true);
}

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

    // 1. Siapkan 20 baris sumber input TUSBAudio (App Playback 1-4, Device Input 1-4, Virtual Playback 1-12)
    juce::AudioBuffer<float> matrixSources (matrixSize, numSamples);
    matrixSources.clear();
    for (int r = 0; r < matrixSize; ++r)
    {
        if (r < totalNumInputChannels)
            matrixSources.copyFrom (r, 0, buffer, r, 0, numSamples);

        matrixRowLevels[r].store (matrixSources.getMagnitude (r, 0, numSamples));
    }

    // 2. Proses 16 Channel DAW Mixer (Analog + Virtual + Sub-Group + Master)
    juce::AudioBuffer<float> fx1Bus (2, numSamples), fx2Bus (2, numSamples), fx3Bus (2, numSamples);
    juce::AudioBuffer<float> subBus1 (2, numSamples), subBus2 (2, numSamples), subBus3 (2, numSamples);
    juce::AudioBuffer<float> masterBus (2, numSamples);
    fx1Bus.clear(); fx2Bus.clear(); fx3Bus.clear();
    subBus1.clear(); subBus2.clear(); subBus3.clear();
    masterBus.clear();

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
    for (int ch = 0; ch < 9; ++ch)
    {
        auto idStr = juce::String (ch + 1);
        int inMode  = static_cast<int> (apvts.getRawParameterValue ("in_" + idStr)->load());
        int outMode = static_cast<int> (apvts.getRawParameterValue ("out_" + idStr)->load());
        bool isSolo = apvts.getRawParameterValue ("solo_" + idStr)->load() > 0.5f;

        if (inMode == 11 || (anySolo && ! isSolo))
        {
            channelLevels[ch].store (0.0f);
            continue;
        }

        chBuf.clear();
        int srcRow = 0;
        bool isStereo = false;

        // Pemetaan baris sesuai TUSBAudio Mixer Control:
        if (inMode >= 1 && inMode <= 4)       { srcRow = 4 + (inMode - 1); isStereo = false; } // Device Input 1..4 (Row 4..7)
        else if (inMode == 5)                 { srcRow = 4; isStereo = true; }                 // Device Input 1+2
        else if (inMode == 6)                 { srcRow = 6; isStereo = true; }                 // Device Input 3+4
        else if (inMode == 7)                 { srcRow = 0; isStereo = true; }                 // App Playback 1+2 (Row 0..1)
        else if (inMode == 8)                 { srcRow = 8; isStereo = true; }                 // Virtual Playback 1+2 (Row 8..9)
        else if (inMode == 9)                 { srcRow = 10; isStereo = true; }                // Virtual Playback 3+4 (Row 10..11)
        else if (inMode == 10)                { srcRow = 14; isStereo = true; }                // Virtual Playback 7+8 (Row 14..15)

        chBuf.copyFrom (0, 0, matrixSources, srcRow, 0, numSamples);
        int srcRowR = isStereo ? ((srcRow + 1) % matrixSize) : srcRow;
        chBuf.copyFrom (1, 0, matrixSources, srcRowR, 0, numSamples);

        processChannelChain (ch, chBuf);

        float s1 = apvts.getRawParameterValue ("fx1_" + idStr)->load();
        float s2 = apvts.getRawParameterValue ("fx2_" + idStr)->load();
        float s3 = apvts.getRawParameterValue ("fx3_" + idStr)->load();
        if (s1 > 0.001f) { fx1Bus.addFrom (0, 0, chBuf, 0, 0, numSamples, s1); fx1Bus.addFrom (1, 0, chBuf, 1, 0, numSamples, s1); }
        if (s2 > 0.001f) { fx2Bus.addFrom (0, 0, chBuf, 0, 0, numSamples, s2); fx2Bus.addFrom (1, 0, chBuf, 1, 0, numSamples, s2); }
        if (s3 > 0.001f) { fx3Bus.addFrom (0, 0, chBuf, 0, 0, numSamples, s3); fx3Bus.addFrom (1, 0, chBuf, 1, 0, numSamples, s3); }

        if (outMode == 2)      { subBus1.addFrom   (0, 0, chBuf, 0, 0, numSamples); subBus1.addFrom   (1, 0, chBuf, 1, 0, numSamples); }
        else if (outMode == 3) { subBus2.addFrom   (0, 0, chBuf, 0, 0, numSamples); subBus2.addFrom   (1, 0, chBuf, 1, 0, numSamples); }
        else if (outMode == 4) { subBus3.addFrom   (0, 0, chBuf, 0, 0, numSamples); subBus3.addFrom   (1, 0, chBuf, 1, 0, numSamples); }
        else                   { masterBus.addFrom (0, 0, chBuf, 0, 0, numSamples); masterBus.addFrom (1, 0, chBuf, 1, 0, numSamples); }
    }

    // FX Returns (CH 10-12)
    juce::AudioBuffer<float>* fxBuffers[3] = { &fx1Bus, &fx2Bus, &fx3Bus };
    for (int f = 0; f < 3; ++f)
    {
        int ch = 9 + f;
        processChannelChain (ch, *fxBuffers[f]);
        masterBus.addFrom (0, 0, *fxBuffers[f], 0, 0, numSamples);
        masterBus.addFrom (1, 0, *fxBuffers[f], 1, 0, numSamples);
    }

    // Sub-Group Buses (CH 13-15)
    juce::AudioBuffer<float>* subBuffers[3] = { &subBus1, &subBus2, &subBus3 };
    for (int b = 0; b < 3; ++b)
    {
        int ch = 12 + b;
        processChannelChain (ch, *subBuffers[b]);
        masterBus.addFrom (0, 0, *subBuffers[b], 0, 0, numSamples);
        masterBus.addFrom (1, 0, *subBuffers[b], 1, 0, numSamples);
    }

    // Master Channel (CH 16)
    processChannelChain (15, masterBus);

    // Masukkan hasil Master Mixer ke Row 0..1 (App Playback 1..2) jika belum ada sinyal eksternal
    if (matrixRowLevels[0].load() < 0.0001f)
        matrixSources.addFrom (0, 0, masterBus, 0, 0, numSamples);
    if (matrixRowLevels[1].load() < 0.0001f)
        matrixSources.addFrom (1, 0, masterBus, 1, 0, numSamples);

    // 3. Evaluasi 20x20 TUSBAudio Routing Matrix (Green 100% / Red 0% + Output Column Faders)
    juce::AudioBuffer<float> matrixDest (matrixSize, numSamples);
    matrixDest.clear();

    for (int c = 0; c < matrixSize; ++c)
    {
        for (int r = 0; r < matrixSize; ++r)
        {
            float cellGain = routingMatrix[r][c].load();
            if (cellGain > 0.001f)
                matrixDest.addFrom (c, 0, matrixSources, r, 0, numSamples, cellGain);
        }

        float colGain = matrixOutGains[c].load();
        matrixDest.applyGain (c, 0, numSamples, colGain);
        matrixColLevels[c].store (matrixDest.getMagnitude (c, 0, numSamples));
    }

    // 4. Kirim ke output hardware Midiplus Studio 4 Pro OTG
    buffer.clear();
    int copyChannels = juce::jmin (totalNumOutputChannels, matrixSize);
    for (int c = 0; c < copyChannels; ++c)
        buffer.copyFrom (c, 0, matrixDest, c, 0, numSamples);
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
