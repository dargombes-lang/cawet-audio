#include "PluginProcessor.h"
#include "PluginEditor.h"
#pragma once
#include <JuceHeader.h>
#include <array>

class GOMBESMixAudioProcessor;

class GOMBESMixAudioProcessorEditor : public juce::AudioProcessorEditor,
                                      private juce::Timer
{
public:
    explicit GOMBESMixAudioProcessorEditor (GOMBESMixAudioProcessor&);
    ~GOMBESMixAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    GOMBESMixAudioProcessor& audioProcessor;
    int selectedChannel = 0;

    struct StripUI
    {
        juce::Label nameLabel;
        juce::TextButton selectBtn { "SELECT" };
        juce::TextButton soloBtn   { "SOLO" };
        juce::TextButton muteBtn   { "MUTE" };
        juce::Slider fader;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> faderAttach;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> soloAttach;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> muteAttach;
        float meterLevel = 0.0f;
    };

    std::array<StripUI, 16> strips;
    juce::Slider gainKnob, panKnob, fx1Knob;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> gainAttach, panAttach, fx1Attach;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GOMBESMixAudioProcessorEditor)
};
