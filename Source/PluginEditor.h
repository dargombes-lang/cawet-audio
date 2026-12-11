#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include <array>
#include <memory>

class GOMBESMixAudioProcessorEditor : public juce::AudioProcessorEditor,
                                      private juce::Timer
{
public:
    explicit GOMBESMixAudioProcessorEditor (GOMBESMixAudioProcessor&);
    ~GOMBESMixAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& e) override;

private:
    void timerCallback() override;
    void selectChannel (int index);
    void refreshInsertButtons();
    void handleInsertSlotClick (int slotIndex);
    bool isChannelVisible (int index) const;
    void updateChannelVisibility();
    void toggleMatrixView();

    struct ChannelStrip
    {
        juce::Label nameLabel;
        juce::ComboBox inBox;
        juce::ComboBox outBox;

        juce::Label gainLbl;
        juce::Slider gainKnob;
        juce::Label panLbl;
        juce::Slider panKnob;

        juce::TextButton selectBtn { "SEL" };
        juce::TextButton soloBtn   { "S" };
        juce::TextButton muteBtn   { "M" };
        juce::Slider fader;
        float meterLevel = 0.0f;

        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> inAttach;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> outAttach;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>   stripGainAttach;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>   stripPanAttach;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>   faderAttach;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>   soloAttach;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>   muteAttach;
    };

    GOMBESMixAudioProcessor& audioProcessor;
    std::array<ChannelStrip, GOMBESMixAudioProcessor::numChannels> strips;

    int selectedChannel = 0;
    int extraChannelsShown = 0;
    bool showMatrixView = false;

    juce::TextButton matrixToggleBtn { "ROUTING MATRIX (20x20)" };
    juce::TextButton matrixResetBtn  { "RESET MATRIX" };
    juce::TextButton addChBtn        { "+ TAMBAH CH (0/5)" };
    juce::TextButton remChBtn        { "- KURANGI CH" };
    juce::TextButton scanVstBtn      { "SCAN VST3" };

    // 20 Output Fader untuk tampilan TUSBAudio Routing Matrix
    std::array<juce::Slider, GOMBESMixAudioProcessor::matrixSize> matrixColFaders;
    juce::Rectangle<int> matrixGridBounds;

    juce::Slider gainKnob, panKnob, fx1Knob, fx2Knob, fx3Knob;
    juce::Label  gainLbl,  panLbl,  fx1Lbl,  fx2Lbl,  fx3Lbl;

    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> gainAttach, panAttach, fx1Attach, fx2Attach, fx3Attach;

    juce::ToggleButton eqOnBtn { "EQ ON" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> eqOnAttach;

    std::array<juce::Label, 4>  eqBandLabels;
    std::array<juce::Slider, 4> eqGainKnobs;
    std::array<juce::Slider, 4> eqFreqKnobs;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 4> eqGainAttaches;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 4> eqFreqAttaches;

    std::array<juce::TextButton, 10> insertButtons;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GOMBESMixAudioProcessorEditor)
};
