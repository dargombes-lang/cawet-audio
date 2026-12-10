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

    for (int i = 0; i < numChannels; ++i)
    {
        auto id = juce::String (i + 1);
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("fader_" + id, "Fader " + id, 0.0f, 1.25f, 0.78f));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("gain_"  + id, "Gain " + id, -18.0f, 24.0f, 0.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("pan_"   + id, "Pan " + id, -1.0f, 1.0f, 0.0f));
        params.push_back (std::make_unique<juce::AudioParameterBool>  ("mute_"  + id, "Mute " + id, false));
        params.push_back (std::make_unique<juce::AudioParameterBool>  ("solo_"  + id, "Solo " + id, false));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("fx1_"   + id, "FX1 Send " + id, 0.0f, 1.0f, 0.0f));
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
    reverbParams.roomSize = 0.65f;
    reverbParams.damping  = 0.45f;
    reverbParams.wetLevel = 0.35f;
    reverbParams.dryLevel = 0.0f;
    reverb.setParameters (reverbParams);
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
            if (cc >= 1 && cc < numChannels)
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

    juce::AudioBuffer<float> mixBus (2, numSamples);
    mixBus.clear();

    juce::AudioBuffer<float> fxSendBus (2, numSamples);
    fxSendBus.clear();

    for (int i = 0; i < numChannels - 1; ++i)
    {
        auto idStr = juce::String (i + 1);
        bool muted = *apvts.getRawParameterValue ("mute_" + idStr) > 0.5f;
        bool solo  = *apvts.getRawParameterValue ("solo_" + idStr) > 0.5f;
        float fader = *apvts.getRawParameterValue ("fader_" + idStr);
        float gainDb = *apvts.getRawParameterValue ("gain_" + idStr);
        float pan = *apvts.getRawParameterValue ("pan_" + idStr);
        float fx1 = *apvts.getRawParameterValue ("fx1_" + idStr);

        bool audible = anySolo ? (solo && !muted) : !muted;
        float linGain = audible ? (fader * juce::Decibels::decibelsToGain (gainDb)) : 0.0f;

        float panL = std::cos ((pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f);
        float panR = std::sin ((pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f);

        float peak = 0.0f;

        // Channel 1-3 (VOKAL, MONO 2, MONO 3) memetakan input fisik mono 0, 1, 2
        // Channel 4-15 memetakan pasangan input stereo dari soundcard / virtual rec
        int srcL = (i < 3) ? i : ((i - 3) * 2);
        int srcR = (i < 3) ? i : (srcL + 1);

        if (srcL < totalIn)
        {
            const float* inL = buffer.getReadPointer (srcL);
            const float* inR = (srcR < totalIn) ? buffer.getReadPointer (srcR) : inL;
            float* outL = mixBus.getWritePointer (0);
            float* outR = mixBus.getWritePointer (1);
            float* fxL  = fxSendBus.getWritePointer (0);
            float* fxR  = fxSendBus.getWritePointer (1);

            for (int s = 0; s < numSamples; ++s)
            {
                float l = inL[s] * linGain * panL;
                float r = inR[s] * linGain * panR;
                outL[s] += l;
                outR[s] += r;
                fxL[s]  += l * fx1;
                fxR[s]  += r * fx1;
                peak = juce::jmax (peak, std::abs (l), std::abs (r));
            }
        }
        channelLevels[i].store (peak);
    }

    if (numSamples > 0)
    {
        juce::dsp::AudioBlock<float> fxBlock (fxSendBus);
        juce::dsp::ProcessContextReplacing<float> fxContext (fxBlock);
        reverb.process (fxContext);
    }

    bool masterMute = *apvts.getRawParameterValue ("mute_16") > 0.5f;
    float masterFader = masterMute ? 0.0f : *apvts.getRawParameterValue ("fader_16");
    float masterPeak = 0.0f;

    buffer.clear();

    // Kirim hasil master mix stereo ke SEMUA pasangan output aktif (Analog Out 1-4, Playback 1-4)
    for (int ch = 0; ch < totalOut; ++ch)
    {
        int busCh = ch % 2;
        float* dst = buffer.getWritePointer (ch);
        const float* mSrc = mixBus.getReadPointer (busCh);
        const float* fSrc = fxSendBus.getReadPointer (busCh);

        for (int s = 0; s < numSamples; ++s)
        {
            float val = juce::jlimit (-1.0f, 1.0f, (mSrc[s] + fSrc[s]) * masterFader);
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
