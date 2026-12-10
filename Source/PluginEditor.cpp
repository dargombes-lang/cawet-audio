#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"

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
    void selectChannel (int index);
    bool isChannelVisible (int index) const;
    void updateChannelVisibility();

    GOMBESMixAudioProcessor& audioProcessor;
    int selectedChannel = 0;
    int extraChannelsShown = 0; // 0 = tampilan ringkas (11 ch), maksimal 5 ch ekstra

    struct StripUI
    {
        juce::Label nameLabel;
        juce::ComboBox inBox;
        juce::ComboBox outBox;
        juce::TextButton selectBtn { "SELECT" };
        juce::TextButton soloBtn   { "SOLO" };
        juce::TextButton muteBtn   { "MUTE" };
        juce::Slider fader;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> inAttach;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> outAttach;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> faderAttach;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> soloAttach;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> muteAttach;
        float meterLevel = 0.0f;
    };

    std::array<StripUI, 16> strips;
    juce::TextButton addChBtn { "+ TAMBAH CH (0/5)" };
    juce::TextButton remChBtn { "- KURANGI CH" };

    juce::Slider gainKnob, panKnob, fx1Knob, fx2Knob;
    juce::Label gainLbl, panLbl, fx1Lbl, fx2Lbl;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> gainAttach, panAttach, fx1Attach, fx2Attach;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GOMBESMixAudioProcessorEditor)
};
