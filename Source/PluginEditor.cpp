#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "PluginEditor.h"

GOMBESMixAudioProcessorEditor::GOMBESMixAudioProcessorEditor (GOMBESMixAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    const juce::StringArray names {
        "VOKAL", "MONO 2", "MONO 3", "HIGH", "MID", "LOW", "SUB",
        "REVERB", "DELAY", "HARMONY", "FX 4", "MUSIK", "BUS 2", "BUS 3", "BUS 4", "MASTER"
    };

    for (int i = 0; i < GOMBESMixAudioProcessor::numChannels; ++i)
    {
        auto idStr = juce::String (i + 1);
        auto& st = strips[i];

        st.nameLabel.setText (names[i], juce::dontSendNotification);
        st.nameLabel.setJustificationType (juce::Justification::centred);
        st.nameLabel.setColour (juce::Label::textColourId, juce::Colours::white);
        st.nameLabel.setColour (juce::Label::backgroundColourId, juce::Colour (0xff0d0f14));
        addAndMakeVisible (st.nameLabel);

        st.selectBtn.onClick = [this, i] { selectedChannel = i; repaint(); };
        addAndMakeVisible (st.selectBtn);

        st.soloBtn.setClickingTogglesState (true);
        st.soloBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffffab00));
        addAndMakeVisible (st.soloBtn);

        st.muteBtn.setClickingTogglesState (true);
        st.muteBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffff2a2a));
        addAndMakeVisible (st.muteBtn);

        st.fader.setSliderStyle (juce::Slider::LinearVertical);
        st.fader.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 52, 18);
        st.fader.setColour (juce::Slider::thumbColourId, i == 15 ? juce::Colours::red : (i == 11 ? juce::Colours::limegreen : juce::Colours::silver));
        addAndMakeVisible (st.fader);

        st.faderAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (audioProcessor.apvts, "fader_" + idStr, st.fader);
        st.soloAttach  = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (audioProcessor.apvts, "solo_" + idStr, st.soloBtn);
        st.muteAttach  = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (audioProcessor.apvts, "mute_" + idStr, st.muteBtn);
    }

    for (auto* k : { &gainKnob, &panKnob, &fx1Knob })
    {
        k->setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 18);
        addAndMakeVisible (*k);
    }

    gainAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (audioProcessor.apvts, "gain_1", gainKnob);
    panAttach  = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (audioProcessor.apvts, "pan_1", panKnob);
    fx1Attach  = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (audioProcessor.apvts, "fx1_1", fx1Knob);

    setSize (1280, 680);
    startTimerHz (30);
}

GOMBESMixAudioProcessorEditor::~GOMBESMixAudioProcessorEditor()
{
    stopTimer();
}

void GOMBESMixAudioProcessorEditor::timerCallback()
{
    for (int i = 0; i < GOMBESMixAudioProcessor::numChannels; ++i)
        strips[i].meterLevel = audioProcessor.channelLevels[i].load();
    repaint();
}

void GOMBESMixAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff0c0e12));

    // Upper Rack Unit
    auto rackArea = getLocalBounds().removeFromTop (210).reduced (8);
    g.setColour (juce::Colour (0xff171a21));
    g.fillRoundedRectangle (rackArea.toFloat(), 6.0f);
    g.setColour (juce::Colour (0xff343b48));
    g.drawRoundedRectangle (rackArea.toFloat(), 6.0f, 1.5f);

    // Branding & 7-Segment Channel Display
    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (24.0f, juce::Font::bold));
    g.drawText ("GOMBESMix PRO — ASIO / VST3 ENGINE", rackArea.reduced (16, 12), juce::Justification::topLeft);

    g.setColour (juce::Colour (0xffff2a2a));
    g.setFont (juce::FontOptions (42.0f, juce::Font::bold));
    g.drawText ("CH " + juce::String (selectedChannel + 1).paddedLeft ('0', 2), rackArea.reduced (16, 48), juce::Justification::topLeft);

    // LED Meters per Channel
    for (int i = 0; i < GOMBESMixAudioProcessor::numChannels; ++i)
    {
        auto fBounds = strips[i].fader.getBounds();
        auto meterRect = juce::Rectangle<int> (fBounds.getRight() - 8, fBounds.getY() + 6, 6, fBounds.getHeight() - 28);
        g.setColour (juce::Colour (0xff050608));
        g.fillRect (meterRect);

        int fillH = static_cast<int> (juce::jlimit (0.0f, 1.0f, strips[i].meterLevel) * meterRect.getHeight());
        g.setColour (strips[i].meterLevel > 0.85f ? juce::Colours::red : juce::Colour (0xff00e676));
        g.fillRect (meterRect.removeFromBottom (fillH));
    }
}

void GOMBESMixAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (6);
    auto topRack = area.removeFromTop (210);

    auto knobArea = topRack.removeFromRight (320).reduced (12, 30);
    int kw = knobArea.getWidth() / 3;
    gainKnob.setBounds (knobArea.removeFromLeft (kw).reduced (4));
    panKnob.setBounds  (knobArea.removeFromLeft (kw).reduced (4));
    fx1Knob.setBounds  (knobArea.reduced (4));

    area.removeFromTop (8);
    int stripW = area.getWidth() / GOMBESMixAudioProcessor::numChannels;

    for (int i = 0; i < GOMBESMixAudioProcessor::numChannels; ++i)
    {
        auto col = area.removeFromLeft (stripW).reduced (2);
        strips[i].nameLabel.setBounds (col.removeFromTop (22));
        col.removeFromTop (3);
        strips[i].selectBtn.setBounds (col.removeFromTop (22));
        col.removeFromTop (3);

        auto smRow = col.removeFromTop (20);
        strips[i].soloBtn.setBounds (smRow.removeFromLeft (smRow.getWidth() / 2).reduced (1));
        strips[i].muteBtn.setBounds (smRow.reduced (1));
        col.removeFromTop (4);

        strips[i].fader.setBounds (col.withTrimmedRight (10));
    }
}
