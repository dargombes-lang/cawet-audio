#include "PluginProcessor.h"
#include "PluginEditor.h"

GOMBESMixAudioProcessor::GOMBESMixAudioProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::discreteChannels (16), true)
                        .withOutput ("Output", juce::AudioChannelSet::discreteChannels (16), true)),
      apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
{
    formatManager.addDefaultFormats();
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

    juce::StringArray inChoices {
        "IN 1 (Mono)", "IN 2 (Mono)", "IN 3 (Mono)", "IN 4 (Mono)",
        "IN 1+2 (Stereo)", "IN 3+4 (Stereo)", "IN 5+6 (Stereo)",
        "IN 7+8 (Stereo)", "IN 9+10 (Stereo)", "FX / BUS", "OFF"
    };

    juce::StringArray outChoices {
        "MASTER", "BUS 1", "BUS 2", "BUS 3",
        "OUT 1+2", "OUT 3+4", "OUT 5+6", "OUT 7+8", "ALL OUT"
    };

    for (int i = 0; i < numChannels; ++i)
    {
        auto id = juce::String (i + 1);
        int defaultIn = 0;

        if (i == 0)      defaultIn = 0;
        else if (i == 1) defaultIn = 1;
        else if (i == 2) defaultIn = 4;
        else if (i == 3) defaultIn = 6;
        else if (i >= 4 && i <= 8) defaultIn = juce::jmin (4 + (i - 4), 8);
        else             defaultIn = 9;

        params.push_back (std::make_unique<juce::AudioParameterFloat>  ("fader_" + id, "Fader " + id, 0.0f, 1.25f, 0.78f));
        params.push_back (std::make_unique<juce::AudioParameterFloat>  ("gain_"  + id, "Gain " + id, -18.0f, 24.0f, 0.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat>  ("pan_"   + id, "Pan " + id, -1.0f, 1.0f, 0.0f));
        params.push_back (std::make_unique<juce::AudioParameterBool>   ("mute_"  + id, "Mute " + id, false));
        params.push_back (std::make_unique<juce::AudioParameterBool>   ("solo_"  + id, "Solo " + id, false));

        // 3 Jalur AUX Send per Channel
        params.push_back (std::make_unique<juce::AudioParameterFloat>  ("fx1_"   + id, "AUX1 Reverb " + id, 0.0f, 1.0f, 0.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat>  ("fx2_"   + id, "AUX2 Delay " + id, 0.0f, 1.0f, 0.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat>  ("fx3_"   + id, "AUX3 Harmony " + id, 0.0f, 1.0f, 0.0f));

        // 4-Band Parametric EQ per Channel (Gain dB & Frequency Hz)
        params.push_back (std::make_unique<juce::AudioParameterBool>   ("eq_on_" + id, "EQ On " + id, true));
        params.push_back (std::make_unique<juce::AudioParameterFloat>  ("eq1_g_" + id, "EQ1 Low Gain " + id, -15.0f, 15.0f, 0.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat>  ("eq1_f_" + id, "EQ1 Low Freq " + id, 30.0f, 400.0f, 100.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat>  ("eq2_g_" + id, "EQ2 LMid Gain " + id, -15.0f, 15.0f, 0.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat>  ("eq2_f_" + id, "EQ2 LMid Freq " + id, 200.0f, 2000.0f, 500.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat>  ("eq3_g_" + id, "EQ3 HMid Gain " + id, -15.0f, 15.0f, 0.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat>  ("eq3_f_" + id, "EQ3 HMid Freq " + id, 1000.0f, 8000.0f, 3000.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat>  ("eq4_g_" + id, "EQ4 High Gain " + id, -15.0f, 15.0f, 0.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat>  ("eq4_f_" + id, "EQ4 High Freq " + id, 4000.0f, 16000.0f, 10000.0f));

        params.push_back (std::make_unique<juce::AudioParameterChoice> ("in_"    + id, "Input Route " + id, inChoices, defaultIn));
        params.push_back (std::make_unique<juce::AudioParameterChoice> ("out_"   + id, "Output Route " + id, outChoices, 0));
    }

    return { params.begin(), params.end() };
}

void GOMBESMixAudioProcessor::scanSystemVST3Plugins()
{
    for (int f = 0; f < formatManager.getNumFormats(); ++f)
    {
        auto* format = formatManager.getFormat (f);
        if (format->canScanForPlugins())
        {
            juce::PluginDirectoryScanner scanner (knownPlugins, *format, format->getDefaultLocationsToSearch(), true, juce::File());
            juce::String pluginName;
            while (scanner.scanNextFile (true, pluginName)) {}
        }
    }
}

bool GOMBESMixAudioProcessor::loadInsertPlugin (int channelIndex, int slotIndex, int knownPluginIndex)
{
    if (channelIndex < 0 || channelIndex >= numChannels || slotIndex < 0 || slotIndex >= numInsertSlots)
        return false;

    auto types = knownPlugins.getTypes();
    if (! juce::isPositiveAndBelow (knownPluginIndex, types.size()))
        return false;

    juce::String errorMsg;
    double sr = getSampleRate() > 0 ? getSampleRate() : 48000.0;
    int bs = getBlockSize() > 0 ? getBlockSize() : 512;

    auto instance = formatManager.createPluginInstance (types[knownPluginIndex], sr, bs, errorMsg);
    if (instance == nullptr)
        return false;

    instance->setPlayConfigDetails (2, 2, sr, bs);
    instance->prepareToPlay (sr, bs);

    const juce::ScopedLock sl (insertLock);
    insertSlots[channelIndex][slotIndex] = std::move (instance);
    return true;
}

void GOMBESMixAudioProcessor::removeInsertPlugin (int channelIndex, int slotIndex)
{
    if (channelIndex < 0 || channelIndex >= numChannels || slotIndex < 0 || slotIndex >= numInsertSlots)
        return;

    const juce::ScopedLock sl (insertLock);
    insertSlots[channelIndex][slotIndex].reset();
}

juce::AudioPluginInstance* GOMBESMixAudioProcessor::getInsertPlugin (int channelIndex, int slotIndex) const
{
    if (channelIndex < 0 || channelIndex >= numChannels || slotIndex < 0 || slotIndex >= numInsertSlots)
        return nullptr;

    return insertSlots[channelIndex][slotIndex].get();
}

juce::String GOMBESMixAudioProcessor::getInsertSlotName (int channelIndex, int slotIndex) const
{
    if (auto* p = getInsertPlugin (channelIndex, slotIndex))
        return p->getName();
    return "[Empty]";
}

void GOMBESMixAudioProcessor::updateChannelEQ (int ch, double sampleRate)
{
    auto id = juce::String (ch + 1);
    float g1 = *apvts.getRawParameterValue ("eq1_g_" + id);
    float f1 = *apvts.getRawParameterValue ("eq1_f_" + id);
    float g2 = *apvts.getRawParameterValue ("eq2_g_" + id);
    float f2 = *apvts.getRawParameterValue ("eq2_f_" + id);
    float g3 = *apvts.getRawParameterValue ("eq3_g_" + id);
    float f3 = *apvts.getRawParameterValue ("eq3_f_" + id);
    float g4 = *apvts.getRawParameterValue ("eq4_g_" + id);
    float f4 = *apvts.getRawParameterValue ("eq4_f_" + id);

    auto c1 = juce::dsp::IIR::Coefficients<float>::makeLowShelf  (sampleRate, f1, 0.707f, juce::Decibels::decibelsToGain (g1));
    auto c2 = juce::dsp::IIR::Coefficients<float>::makePeakFilter (sampleRate, f2, 1.41f,  juce::Decibels::decibelsToGain (g2));
    auto c3 = juce::dsp::IIR::Coefficients<float>::makePeakFilter (sampleRate, f3, 1.41f,  juce::Decibels::decibelsToGain (g3));
    auto c4 = juce::dsp::IIR::Coefficients<float>::makeHighShelf (sampleRate, f4, 0.707f, juce::Decibels::decibelsToGain (g4));

    *channelEQs[ch].b1L.coefficients = *c1;
    *channelEQs[ch].b1R.coefficients = *c1;
    *channelEQs[ch].b2L.coefficients = *c2;
    *channelEQs[ch].b2R.coefficients = *c2;
    *channelEQs[ch].b3L.coefficients = *c3;
    *channelEQs[ch].b3R.coefficients = *c3;
    *channelEQs[ch].b4L.coefficients = *c4;
    *channelEQs[ch].b4R.coefficients = *c4;
}

void GOMBESMixAudioProcessor::processChannelChain (int ch, juce::AudioBuffer<float>& stereoBuf)
{
    const int numSamples = stereoBuf.getNumSamples();
    if (numSamples <= 0)
        return;

    auto id = juce::String (ch + 1);
    bool eqEnabled = *apvts.getRawParameterValue ("eq_on_" + id) > 0.5f;

    // 1. Proses 4-Band Parametric EQ
    if (eqEnabled)
    {
        double sr = getSampleRate() > 0 ? getSampleRate() : 48000.0;
        updateChannelEQ (ch, sr);

        juce::dsp::AudioBlock<float> block (stereoBuf);
        auto leftBlock  = block.getSingleChannelBlock (0);
        auto rightBlock = block.getSingleChannelBlock (1);

        juce::dsp::ProcessContextReplacing<float> ctxL (leftBlock);
        juce::dsp::ProcessContextReplacing<float> ctxR (rightBlock);

        channelEQs[ch].b1L.process (ctxL);
        channelEQs[ch].b2L.process (ctxL);
        channelEQs[ch].b3L.process (ctxL);
        channelEQs[ch].b4L.process (ctxL);

        channelEQs[ch].b1R.process (ctxR);
        channelEQs[ch].b2R.process (ctxR);
        channelEQs[ch].b3R.process (ctxR);
        channelEQs[ch].b4R.process (ctxR);
    }

    // 2. Proses 10 Slot Insert Plugin VST3 Secara Berurutan
    juce::MidiBuffer emptyMidi;
    const juce::ScopedTryLock sl (insertLock);
    if (sl.isLocked())
    {
        for (int s = 0; s < numInsertSlots; ++s)
        {
            if (auto* plugin = insertSlots[ch][s].get())
            {
                if (! plugin->isSuspended())
                    plugin->processBlock (stereoBuf, emptyMidi);
            }
        }
    }
}

void GOMBESMixAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    juce::dsp::ProcessSpec monoSpec   { sampleRate, static_cast<juce::uint32> (samplesPerBlock), 1 };
    juce::dsp::ProcessSpec stereoSpec { sampleRate, static_cast<juce::uint32> (samplesPerBlock), 2 };

    for (int i = 0; i < numChannels; ++i)
    {
        channelEQs[i].b1L.prepare (monoSpec); channelEQs[i].b1R.prepare (monoSpec);
        channelEQs[i].b2L.prepare (monoSpec); channelEQs[i].b2R.prepare (monoSpec);
        channelEQs[i].b3L.prepare (monoSpec); channelEQs[i].b3R.prepare (monoSpec);
        channelEQs[i].b4L.prepare (monoSpec); channelEQs[i].b4R.prepare (monoSpec);
        updateChannelEQ (i, sampleRate);
    }

    {
        const juce::ScopedLock sl (insertLock);
        for (auto& chSlots : insertSlots)
            for (auto& slot : chSlots)
                if (slot != nullptr)
                    slot->prepareToPlay (sampleRate, samplesPerBlock);
    }

    reverb.prepare (stereoSpec);
    reverbParams.roomSize = 0.72f;
    reverbParams.damping  = 0.40f;
    reverbParams.wetLevel = 0.85f;
    reverbParams.dryLevel = 0.0f;
    reverb.setParameters (reverbParams);

    int maxDelaySamples = static_cast<int> (sampleRate * 2.0);
    delayBuffer.setSize (2, juce::jmax (1024, maxDelaySamples));
    delayBuffer.clear();
    delayWritePos = 0;
}

void GOMBESMixAudioProcessor::releaseResources()
{
    const juce::ScopedLock sl (insertLock);
    for (auto& chSlots : insertSlots)
        for (auto& slot : chSlots)
            if (slot != nullptr)
                slot->releaseResources();
}

bool GOMBESMixAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return ! layouts.getMainOutputChannelSet().isDisabled();
}

void GOMBESMixAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int totalIn    = getTotalNumInputChannels();
    const int totalOut   = getTotalNumOutputChannels();

    for (const auto metadata : midiMessages)
    {
        const auto msg = metadata.getMessage();
        if (msg.isController())
        {
            int cc = msg.getControllerNumber();
            if (cc >= 1 && cc <= numChannels)
            {
                if (auto* param = apvts.getParameter ("fader_" + juce::String (cc)))
                    param->setValueNotifyingHost (msg.getControllerValue() / 127.0f);
            }
        }
    }

    bool anySolo = false;
    for (int i = 0; i < numChannels - 1; ++i)
        if (*apvts.getRawParameterValue ("solo_" + juce::String (i + 1)) > 0.5f)
            anySolo = true;

    juce::AudioBuffer<float> inputCopy (juce::jmax (1, totalIn), numSamples);
    inputCopy.clear();
    for (int ch = 0; ch < totalIn; ++ch)
        inputCopy.copyFrom (ch, 0, buffer, ch, 0, numSamples);

    juce::AudioBuffer<float> masterBus (2, numSamples);
    masterBus.clear();

    juce::AudioBuffer<float> directOutBus (juce::jmax (2, totalOut), numSamples);
    directOutBus.clear();

    juce::AudioBuffer<float> auxReverbBus (2, numSamples);
    juce::AudioBuffer<float> auxDelayBus  (2, numSamples);
    juce::AudioBuffer<float> auxHarmBus   (2, numSamples);
    auxReverbBus.clear();
    auxDelayBus.clear();
    auxHarmBus.clear();

    std::array<juce::AudioBuffer<float>, 3> groupBuses;
    for (int b = 0; b < 3; ++b)
    {
        groupBuses[b].setSize (2, numSamples, false, false, true);
        groupBuses[b].clear();
    }

    auto routeStereoSignal = [&] (int outRoute, const float* sigL, const float* sigR)
    {
        for (int s = 0; s < numSamples; ++s)
        {
            float l = sigL[s];
            float r = sigR[s];

            if (outRoute == 0 || outRoute == 8)
            {
                masterBus.addSample (0, s, l);
                masterBus.addSample (1, s, r);
            }
            else if (outRoute >= 1 && outRoute <= 3)
            {
                groupBuses[outRoute - 1].addSample (0, s, l);
                groupBuses[outRoute - 1].addSample (1, s, r);
            }

            if (outRoute >= 4 && outRoute <= 7)
            {
                int dstL = (outRoute - 4) * 2;
                int dstR = dstL + 1;
                if (dstL < totalOut) directOutBus.addSample (dstL, s, l);
                if (dstR < totalOut) directOutBus.addSample (dstR, s, r);
            }
            else if (outRoute == 8)
            {
                for (int ch = 0; ch < totalOut; ++ch)
                    directOutBus.addSample (ch, s, (ch % 2 == 0) ? l : r);
            }
        }
    };

    // TAHAP 1: Channel Input (CH 1 - CH 9) -> Parametric EQ -> 10 Insert Slots -> AUX Sends -> Routing
    for (int i = 0; i <= 8; ++i)
    {
        auto idStr = juce::String (i + 1);
        bool muted   = *apvts.getRawParameterValue ("mute_" + idStr) > 0.5f;
        bool solo    = *apvts.getRawParameterValue ("solo_" + idStr) > 0.5f;
        float fader  = *apvts.getRawParameterValue ("fader_" + idStr);
        float gainDb = *apvts.getRawParameterValue ("gain_" + idStr);
        float pan    = *apvts.getRawParameterValue ("pan_" + idStr);
        float fx1    = *apvts.getRawParameterValue ("fx1_" + idStr);
        float fx2    = *apvts.getRawParameterValue ("fx2_" + idStr);
        float fx3    = *apvts.getRawParameterValue ("fx3_" + idStr);
        int inRoute  = static_cast<int> (*apvts.getRawParameterValue ("in_" + idStr));
        int outRoute = static_cast<int> (*apvts.getRawParameterValue ("out_" + idStr));

        bool audible = anySolo ? (solo && !muted) : !muted;
        float linGain = audible ? (fader * juce::Decibels::decibelsToGain (gainDb)) : 0.0f;

        float panL = std::cos ((pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f);
        float panR = std::sin ((pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f);

        int srcL = -1, srcR = -1;
        if (inRoute >= 0 && inRoute <= 3)
        {
            srcL = inRoute;
            srcR = inRoute;
        }
        else if (inRoute >= 4 && inRoute <= 8)
        {
            srcL = (inRoute - 4) * 2;
            srcR = srcL + 1;
        }

        float peak = 0.0f;
        if (srcL >= 0 && srcL < totalIn && linGain > 0.0f)
        {
            juce::AudioBuffer<float> chBuf (2, numSamples);
            const float* inL = inputCopy.getReadPointer (srcL);
            const float* inR = (srcR >= 0 && srcR < totalIn) ? inputCopy.getReadPointer (srcR) : inL;
            float* cL = chBuf.getWritePointer (0);
            float* cR = chBuf.getWritePointer (1);

            for (int s = 0; s < numSamples; ++s)
            {
                cL[s] = inL[s] * juce::Decibels::decibelsToGain (gainDb);
                cR[s] = inR[s] * juce::Decibels::decibelsToGain (gainDb);
            }

            // Jalankan Parametric EQ 4-Band & 10 Slot Insert VST3 pada channel ini
            processChannelChain (i, chBuf);

            for (int s = 0; s < numSamples; ++s)
            {
                float l = cL[s] * (audible ? fader : 0.0f) * panL;
                float r = cR[s] * (audible ? fader : 0.0f) * panR;
                cL[s] = l;
                cR[s] = r;

                auxReverbBus.addSample (0, s, l * fx1);
                auxReverbBus.addSample (1, s, r * fx1);
                auxDelayBus.addSample  (0, s, l * fx2);
                auxDelayBus.addSample  (1, s, r * fx2);
                auxHarmBus.addSample   (0, s, l * fx3);
                auxHarmBus.addSample   (1, s, r * fx3);

                peak = juce::jmax (peak, std::abs (l), std::abs (r));
            }
            routeStereoSignal (outRoute, cL, cR);
        }
        channelLevels[i].store (peak);
    }

    // TAHAP 2: DSP Internal AUX FX (Reverb & Stereo Delay)
    if (numSamples > 0)
    {
        juce::dsp::AudioBlock<float> revBlock (auxReverbBus);
        juce::dsp::ProcessContextReplacing<float> revCtx (revBlock);
        reverb.process (revCtx);

        int dBufLen = delayBuffer.getNumSamples();
        int delayOffset = juce::jmin (dBufLen - 1, static_cast<int> (getSampleRate() * 0.32));
        float* dWriteL = delayBuffer.getWritePointer (0);
        float* dWriteR = delayBuffer.getWritePointer (1);
        float* fxDelL  = auxDelayBus.getWritePointer (0);
        float* fxDelR  = auxDelayBus.getWritePointer (1);

        for (int s = 0; s < numSamples; ++s)
        {
            int readPos = (delayWritePos - delayOffset + dBufLen) % dBufLen;
            float delayedL = dWriteL[readPos];
            float delayedR = dWriteR[readPos];

            dWriteL[delayWritePos] = fxDelL[s] + delayedR * 0.42f;
            dWriteR[delayWritePos] = fxDelR[s] + delayedL * 0.42f;

            fxDelL[s] = delayedL;
            fxDelR[s] = delayedR;

            delayWritePos = (delayWritePos + 1) % dBufLen;
        }
    }

    // TAHAP 3: 3 Channel FX Return (CH 10 REVERB, CH 11 DELAY, CH 12 HARMONY) + EQ & 10 Insert Slots
    for (int i = 9; i <= 11; ++i)
    {
        auto idStr = juce::String (i + 1);
        bool muted   = *apvts.getRawParameterValue ("mute_" + idStr) > 0.5f;
        bool solo    = *apvts.getRawParameterValue ("solo_" + idStr) > 0.5f;
        float fader  = *apvts.getRawParameterValue ("fader_" + idStr);
        float gainDb = *apvts.getRawParameterValue ("gain_" + idStr);
        float pan    = *apvts.getRawParameterValue ("pan_" + idStr);
        int inRoute  = static_cast<int> (*apvts.getRawParameterValue ("in_" + idStr));
        int outRoute = static_cast<int> (*apvts.getRawParameterValue ("out_" + idStr));

        bool audible = anySolo ? (solo && !muted) : !muted;
        float linGain = audible ? (fader * juce::Decibels::decibelsToGain (gainDb)) : 0.0f;
        float panL = std::cos ((pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f);
        float panR = std::sin ((pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f);

        juce::AudioBuffer<float> fxBuf (2, numSamples);
        fxBuf.clear();

        if (inRoute == 9)
        {
            if (i == 9)       fxBuf.makeCopyOf (auxReverbBus, true);
            else if (i == 10) fxBuf.makeCopyOf (auxDelayBus, true);
            else if (i == 11) fxBuf.makeCopyOf (auxHarmBus, true);
        }
        else if (inRoute >= 0 && inRoute <= 8)
        {
            int srcL = (inRoute <= 3) ? inRoute : ((inRoute - 4) * 2);
            int srcR = (inRoute <= 3) ? inRoute : (srcL + 1);
            if (srcL < totalIn) fxBuf.copyFrom (0, 0, inputCopy, srcL, 0, numSamples);
            if (srcR < totalIn) fxBuf.copyFrom (1, 0, inputCopy, srcR, 0, numSamples);
        }

        processChannelChain (i, fxBuf);

        float peak = 0.0f;
        if (linGain > 0.0f)
        {
            float* fL = fxBuf.getWritePointer (0);
            float* fR = fxBuf.getWritePointer (1);
            for (int s = 0; s < numSamples; ++s)
            {
                fL[s] *= linGain * panL;
                fR[s] *= linGain * panR;
                peak = juce::jmax (peak, std::abs (fL[s]), std::abs (fR[s]));
            }
            routeStereoSignal (outRoute, fL, fR);
        }
        channelLevels[i].store (peak);
    }

    // TAHAP 4: 3 Channel Sub-Group BUS (CH 13 BUS 1, CH 14 BUS 2, CH 15 BUS 3) + EQ & 10 Insert Slots + AUX Sends
    for (int b = 0; b < 3; ++b)
    {
        int i = 12 + b;
        auto idStr = juce::String (i + 1);
        bool muted   = *apvts.getRawParameterValue ("mute_" + idStr) > 0.5f;
        bool solo    = *apvts.getRawParameterValue ("solo_" + idStr) > 0.5f;
        float fader  = *apvts.getRawParameterValue ("fader_" + idStr);
        float gainDb = *apvts.getRawParameterValue ("gain_" + idStr);
        float pan    = *apvts.getRawParameterValue ("pan_" + idStr);
        float fx1    = *apvts.getRawParameterValue ("fx1_" + idStr);
        float fx2    = *apvts.getRawParameterValue ("fx2_" + idStr);
        float fx3    = *apvts.getRawParameterValue ("fx3_" + idStr);
        int outRoute = static_cast<int> (*apvts.getRawParameterValue ("out_" + idStr));

        processChannelChain (i, groupBuses[b]);

        bool audible = anySolo ? (solo && !muted) : !muted;
        float linGain = audible ? (fader * juce::Decibels::decibelsToGain (gainDb)) : 0.0f;
        float panL = std::cos ((pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f);
        float panR = std::sin ((pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f);

        float peak = 0.0f;
        if (linGain > 0.0f)
        {
            float* bL = groupBuses[b].getWritePointer (0);
            float* bR = groupBuses[b].getWritePointer (1);
            for (int s = 0; s < numSamples; ++s)
            {
                bL[s] *= linGain * panL;
                bR[s] *= linGain * panR;

                masterBus.addSample (0, s, bL[s] * fx1 * 0.25f);
                masterBus.addSample (1, s, bR[s] * (fx2 + fx3) * 0.25f);

                peak = juce::jmax (peak, std::abs (bL[s]), std::abs (bR[s]));
            }
            int safeOut = (outRoute >= 1 && outRoute <= 3) ? 0 : outRoute;
            routeStereoSignal (safeOut, bL, bR);
        }
        channelLevels[i].store (peak);
    }

    // TAHAP 5: MASTER BUS (CH 16) + Master Parametric EQ & 10 Master Insert Slots
    processChannelChain (15, masterBus);

    bool masterMute = *apvts.getRawParameterValue ("mute_16") > 0.5f;
    float masterFader = masterMute ? 0.0f : *apvts.getRawParameterValue ("fader_16");
    int masterOutRoute = static_cast<int> (*apvts.getRawParameterValue ("out_16"));
    float masterPeak = 0.0f;

    buffer.clear();

    for (int ch = 0; ch < totalOut; ++ch)
    {
        int busCh = ch % 2;
        float* dst = buffer.getWritePointer (ch);
        const float* dSrc = directOutBus.getReadPointer (ch);
        const float* mSrc = masterBus.getReadPointer (busCh);

        bool sendMasterToThisPair = (masterOutRoute == 0 || masterOutRoute == 8)
                                 || (masterOutRoute >= 4 && masterOutRoute <= 7
                                     && ((masterOutRoute - 4) * 2 == ch || (masterOutRoute - 4) * 2 + 1 == ch));

        for (int s = 0; s < numSamples; ++s)
        {
            float mVal = sendMasterToThisPair ? (mSrc[s] * masterFader) : 0.0f;
            float val  = juce::jlimit (-1.0f, 1.0f, dSrc[s] + mVal);
            dst[s] = val;
            if (ch < 2)
                masterPeak = juce::jmax (masterPeak, std::abs (val));
        }
    }
    channelLevels[15].store (masterPeak);
}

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
