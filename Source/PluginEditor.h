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
    void refreshInsertButtons();
    void handleInsertSlotClick (int slotIndex);

    GOMBESMixAudioProcessor& audioProcessor;
    int selectedChannel = 0;
    int extraChannelsShown = 0;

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
    juce::TextButton addChBtn  { "+ TAMBAH CH (0/5)" };
    juce::TextButton remChBtn  { "- KURANGI CH" };
    juce::TextButton scanVstBtn { "SCAN VST3" };

    // Kontrol Preamp, Pan & 3 AUX Sends untuk Channel Terpilih
    juce::Slider gainKnob, panKnob, fx1Knob, fx2Knob, fx3Knob;
    juce::Label gainLbl, panLbl, fx1Lbl, fx2Lbl, fx3Lbl;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> gainAttach, panAttach, fx1Attach, fx2Attach, fx3Attach;

    // Kontrol 4-Band Parametric EQ untuk Channel Terpilih
    juce::ToggleButton eqOnBtn { "EQ ON" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> eqOnAttach;
    std::array<juce::Slider, 4> eqGainKnobs, eqFreqKnobs;
    std::array<juce::Label, 4> eqBandLabels;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 4> eqGainAttaches, eqFreqAttaches;

    // 10 Slot Insert Plugin VST3 untuk Channel Terpilih
    std::array<juce::TextButton, 10> insertButtons;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GOMBESMixAudioProcessorEditor)
};
