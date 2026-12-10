#include "PluginProcessor.h"
#include "PluginEditor.h"

GOMBESMixAudioProcessor::GOMBESMixAudioProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::discreteChannels (16), true)
                        .withOutput ("Output", juce::AudioChannelSet::discreteChannels (16), true)),
      apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
{
    for (auto& lvl : channelLevels)
        lvl.store (0.0f);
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

        if (i == 0)      defaultIn = 0; // CH 1: IN 1 (Mono)
        else if (i == 1) defaultIn = 1; // CH 2: IN 2 (Mono)
        else if (i == 2) defaultIn = 4; // CH 3: IN 1+2 (Stereo)
        else if (i == 3) defaultIn = 6; // CH 4: IN 5+6 (Stereo) - MUSIK
        else if (i >= 4 && i <= 8) defaultIn = juce::jmin (4 + (i - 4), 8); // CH 5-9: Ekstra
        else             defaultIn = 9; // CH 10-16: FX / BUS / MASTER

        params.push_back (std::make_unique<juce::AudioParameterFloat>  ("fader_" + id, "Fader " + id, 0.0f, 1.25f, 0.78f));
        params.push_back (std::make_unique<juce::AudioParameterFloat>  ("gain_"  + id, "Gain " + id, -18.0f, 24.0f, 0.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat>  ("pan_"   + id, "Pan " + id, -1.0f, 1.0f, 0.0f));
        params.push_back (std::make_unique<juce::AudioParameterBool>   ("mute_"  + id, "Mute " + id, false));
        params.push_back (std::make_unique<juce::AudioParameterBool>   ("solo_"  + id, "Solo " + id, false));
        params.push_back (std::make_unique<juce::AudioParameterFloat>  ("fx1_"   + id, "AUX1 Reverb " + id, 0.0f, 1.0f, 0.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat>  ("fx2_"   + id, "AUX2 Delay " + id, 0.0f, 1.0f, 0.0f));
        params.push_back (std::make_unique<juce::AudioParameterChoice> ("in_"    + id, "Input Route " + id, inChoices, defaultIn));
        params.push_back (std::make_unique<juce::AudioParameterChoice> ("out_"   + id, "Output Route " + id, outChoices, 0));
    }

    return { params.begin(), params.end() };
}

void GOMBESMixAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    juce::dsp::ProcessSpec monoSpec   { sampleRate, static_cast<juce::uint32> (samplesPerBlock), 1 };
    juce::dsp::ProcessSpec stereoSpec { sampleRate, static_cast<juce::uint32> (samplesPerBlock), 2 };

    for (int i = 0; i < numChannels; ++i)
    {
        lowEqL[i].prepare (monoSpec);
        lowEqR[i].prepare (monoSpec);
        highEqL[i].prepare (monoSpec);
        highEqR[i].prepare (monoSpec);
        *lowEqL[i].coefficients  = *juce::dsp::IIR::Coefficients<float>::makeLowShelf  (sampleRate, 120.0f,  0.707f, 1.0f);
        *lowEqR[i].coefficients  = *juce::dsp::IIR::Coefficients<float>::makeLowShelf  (sampleRate, 120.0f,  0.707f, 1.0f);
        *highEqL[i].coefficients = *juce::dsp::IIR::Coefficients<float>::makeHighShelf (sampleRate, 8000.0f, 0.707f, 1.0f);
        *highEqR[i].coefficients = *juce::dsp::IIR::Coefficients<float>::makeHighShelf (sampleRate, 8000.0f, 0.707f, 1.0f);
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

    // TAHAP 1: Proses Channel Input (CH 1 - CH 9)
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
                float l = inL[s] * linGain * panL;
                float r = inR[s] * linGain * panR;
                cL[s] = l;
                cR[s] = r;

                auxReverbBus.addSample (0, s, l * fx1);
                auxReverbBus.addSample (1, s, r * fx1);
                auxDelayBus.addSample  (0, s, l * fx2);
                auxDelayBus.addSample  (1, s, r * fx2);
                auxHarmBus.addSample   (0, s, l * (fx1 * 0.5f));
                auxHarmBus.addSample   (1, s, r * (fx2 * 0.5f));

                peak = juce::jmax (peak, std::abs (l), std::abs (r));
            }
            routeStereoSignal (outRoute, cL, cR);
        }
        channelLevels[i].store (peak);
    }

    // TAHAP 2: Proses DSP Internal untuk 3 AUX FX (Reverb & Stereo Delay)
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

    // TAHAP 3: Proses 3 Channel FX Return (CH 10 REVERB, CH 11 DELAY, CH 12 HARMONY)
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

    // TAHAP 4: Proses 3 Channel Sub-Group BUS (CH 13 BUS 1, CH 14 BUS 2, CH 15 BUS 3)
    for (int b = 0; b < 3; ++b)
    {
        int i = 12 + b;
        auto idStr = juce::String (i + 1);
        bool muted   = *apvts.getRawParameterValue ("mute_" + idStr) > 0.5f;
        bool solo    = *apvts.getRawParameterValue ("solo_" + idStr) > 0.5f;
        float fader  = *apvts.getRawParameterValue ("fader_" + idStr);
        float gainDb = *apvts.getRawParameterValue ("gain_" + idStr);
        float pan    = *apvts.getRawParameterValue ("pan_" + idStr);
        int outRoute = static_cast<int> (*apvts.getRawParameterValue ("out_" + idStr));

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
                peak = juce::jmax (peak, std::abs (bL[s]), std::abs (bR[s]));
            }
            int safeOut = (outRoute >= 1 && outRoute <= 3) ? 0 : outRoute;
            routeStereoSignal (safeOut, bL, bR);
        }
        channelLevels[i].store (peak);
    }

    // TAHAP 5: Proses 1 MASTER BUS (CH 16)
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
