#include "PluginProcessor.h"
#include "PluginEditor.h"

GOMBESMixAudioProcessorEditor::GOMBESMixAudioProcessorEditor (GOMBESMixAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    const juce::StringArray names {
        "VOKAL", "MONO 2", "STEREO 1", "MUSIK",
        "EXTRA 1", "EXTRA 2", "EXTRA 3", "EXTRA 4", "EXTRA 5",
        "REVERB", "DELAY", "HARMONY",
        "BUS 1", "BUS 2", "BUS 3", "MASTER"
    };

    const juce::StringArray inChoices {
        "IN 1 (Mono)", "IN 2 (Mono)", "IN 3 (Mono)", "IN 4 (Mono)",
        "IN 1+2 (Stereo)", "IN 3+4 (Stereo)", "IN 5+6 (Stereo)",
        "IN 7+8 (Stereo)", "IN 9+10 (Stereo)", "FX / BUS", "OFF"
    };

    const juce::StringArray outChoices {
        "MASTER", "BUS 1", "BUS 2", "BUS 3",
        "OUT 1+2", "OUT 3+4", "OUT 5+6", "OUT 7+8", "ALL OUT"
    };

    for (int i = 0; i < GOMBESMixAudioProcessor::numChannels; ++i)
    {
        auto idStr = juce::String (i + 1);
        auto& st = strips[i];

        st.nameLabel.setText (names[i], juce::dontSendNotification);
        st.nameLabel.setJustificationType (juce::Justification::centred);
        st.nameLabel.setColour (juce::Label::textColourId, juce::Colours::white);

        if (i >= 9 && i <= 11)
            st.nameLabel.setColour (juce::Label::backgroundColourId, juce::Colour (0xff2b1e4a)); // Ungu: 3 FX
        else if (i >= 12 && i <= 14)
            st.nameLabel.setColour (juce::Label::backgroundColourId, juce::Colour (0xff123842)); // Biru: 3 BUS
        else if (i >= 4 && i <= 8)
            st.nameLabel.setColour (juce::Label::backgroundColourId, juce::Colour (0xff2a2f3a)); // Abu-abu: 5 Extra CH
        else
            st.nameLabel.setColour (juce::Label::backgroundColourId, juce::Colour (0xff0d0f14));
        addAndMakeVisible (st.nameLabel);

        st.inBox.addItemList (inChoices, 1);
        st.inBox.setEnabled (i < 12);
        addAndMakeVisible (st.inBox);

        st.outBox.addItemList (outChoices, 1);
        addAndMakeVisible (st.outBox);

        st.selectBtn.onClick = [this, i] { selectChannel (i); };
        addAndMakeVisible (st.selectBtn);

        st.soloBtn.setClickingTogglesState (true);
        st.soloBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffffab00));
        addAndMakeVisible (st.soloBtn);

        st.muteBtn.setClickingTogglesState (true);
        st.muteBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffff2a2a));
        addAndMakeVisible (st.muteBtn);

        st.fader.setSliderStyle (juce::Slider::LinearVertical);
        st.fader.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 52, 18);
        st.fader.setColour (juce::Slider::thumbColourId,
            i == 15 ? juce::Colours::red :
            (i >= 12 ? juce::Colours::deepskyblue :
            (i >= 9 && i <= 11 ? juce::Colours::mediumpurple :
            (i == 2 || i == 3 ? juce::Colours::limegreen : juce::Colours::silver))));
        addAndMakeVisible (st.fader);

        st.inAttach    = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (audioProcessor.apvts, "in_" + idStr, st.inBox);
        st.outAttach   = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (audioProcessor.apvts, "out_" + idStr, st.outBox);
        st.faderAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>   (audioProcessor.apvts, "fader_" + idStr, st.fader);
        st.soloAttach  = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>   (audioProcessor.apvts, "solo_" + idStr, st.soloBtn);
        st.muteAttach  = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>   (audioProcessor.apvts, "mute_" + idStr, st.muteBtn);
    }

    addChBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff00897b));
    addChBtn.onClick = [this]
    {
        if (extraChannelsShown < 5)
        {
            ++extraChannelsShown;
            updateChannelVisibility();
        }
    };
    addAndMakeVisible (addChBtn);

    remChBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff37474f));
    remChBtn.onClick = [this]
    {
        if (extraChannelsShown > 0)
        {
            --extraChannelsShown;
            if (! isChannelVisible (selectedChannel))
                selectChannel (0);
            updateChannelVisibility();
        }
    };
    addAndMakeVisible (remChBtn);

    auto setupKnob = [this] (juce::Slider& k, juce::Label& lbl, const juce::String& title)
    {
        k.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 56, 18);
        addAndMakeVisible (k);

        lbl.setText (title, juce::dontSendNotification);
        lbl.setJustificationType (juce::Justification::centred);
        lbl.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
        addAndMakeVisible (lbl);
    };

    setupKnob (gainKnob, gainLbl, "GAIN");
    setupKnob (panKnob,  panLbl,  "PAN");
    setupKnob (fx1Knob,  fx1Lbl,  "AUX 1 REV");
    setupKnob (fx2Knob,  fx2Lbl,  "AUX 2 DLY");

    selectChannel (0);
    setSize (1140, 720);
    updateChannelVisibility();
    startTimerHz (30);
}

GOMBESMixAudioProcessorEditor::~GOMBESMixAudioProcessorEditor()
{
    stopTimer();
}

bool GOMBESMixAudioProcessorEditor::isChannelVisible (int index) const
{
    if (index >= 4 && index <= 8)
        return (index - 4) < extraChannelsShown;
    return true;
}

void GOMBESMixAudioProcessorEditor::updateChannelVisibility()
{
    addChBtn.setButtonText ("+ TAMBAH CH (" + juce::String (extraChannelsShown) + "/5)");
    addChBtn.setEnabled (extraChannelsShown < 5);
    remChBtn.setEnabled (extraChannelsShown > 0);

    for (int i = 0; i < GOMBESMixAudioProcessor::numChannels; ++i)
    {
        bool vis = isChannelVisible (i);
        strips[i].nameLabel.setVisible (vis);
        strips[i].inBox.setVisible (vis);
        strips[i].outBox.setVisible (vis);
        strips[i].selectBtn.setVisible (vis);
        strips[i].soloBtn.setVisible (vis);
        strips[i].muteBtn.setVisible (vis);
        strips[i].fader.setVisible (vis);
    }

    resized();
    repaint();
}

void GOMBESMixAudioProcessorEditor::selectChannel (int index)
{
    selectedChannel = index;
    auto idStr = juce::String (index + 1);

    gainAttach.reset();
    panAttach.reset();
    fx1Attach.reset();
    fx2Attach.reset();

    gainAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (audioProcessor.apvts, "gain_" + idStr, gainKnob);
    panAttach  = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (audioProcessor.apvts, "pan_"  + idStr, panKnob);
    fx1Attach  = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (audioProcessor.apvts, "fx1_"  + idStr, fx1Knob);
    fx2Attach  = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (audioProcessor.apvts, "fx2_"  + idStr, fx2Knob);

    for (int i = 0; i < GOMBESMixAudioProcessor::numChannels; ++i)
        strips[i].selectBtn.setColour (juce::TextButton::buttonColourId, i == index ? juce::Colour (0xff00c853) : juce::Colour (0xff232834));

    repaint();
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

    auto rackArea = getLocalBounds().removeFromTop (196).reduced (8);
    g.setColour (juce::Colour (0xff171a21));
    g.fillRoundedRectangle (rackArea.toFloat(), 6.0f);
    g.setColour (juce::Colour (0xff343b48));
    g.drawRoundedRectangle (rackArea.toFloat(), 6.0f, 1.5f);

    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    g.drawText ("GOMBESMix PRO - COMPACT CONSOLE", rackArea.reduced (16, 12), juce::Justification::topLeft);

    g.setColour (juce::Colour (0xffff2a2a));
    g.setFont (juce::FontOptions (38.0f, juce::Font::bold));
    g.drawText ("CH " + juce::String (selectedChannel + 1).paddedLeft ('0', 2) + " - " + strips[selectedChannel].nameLabel.getText(),
                rackArea.reduced (16, 46), juce::Justification::topLeft);

    g.setColour (juce::Colours::lightgrey);
    g.setFont (juce::FontOptions (14.0f));
    g.drawText ("IN: " + strips[selectedChannel].inBox.getText() + "   |   OUT: " + strips[selectedChannel].outBox.getText(),
                rackArea.reduced (16, 96), juce::Justification::topLeft);

    for (int i = 0; i < GOMBESMixAudioProcessor::numChannels; ++i)
    {
        if (! isChannelVisible (i))
            continue;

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
    auto topRack = area.removeFromTop (196);

    auto rightControls = topRack.removeFromRight (440).reduced (10, 12);
    auto btnRow = rightControls.removeFromTop (28);
    addChBtn.setBounds (btnRow.removeFromLeft (btnRow.getWidth() / 2).reduced (2));
    remChBtn.setBounds (btnRow.reduced (2));

    rightControls.removeFromTop (6);
    int kw = rightControls.getWidth() / 4;

    auto layoutKnob = [&] (juce::Slider& k, juce::Label& lbl)
    {
        auto slot = rightControls.removeFromLeft (kw).reduced (4);
        lbl.setBounds (slot.removeFromTop (16));
        k.setBounds (slot);
    };

    layoutKnob (gainKnob, gainLbl);
    layoutKnob (panKnob,  panLbl);
    layoutKnob (fx1Knob,  fx1Lbl);
    layoutKnob (fx2Knob,  fx2Lbl);

    area.removeFromTop (6);

    int visibleCount = 11 + extraChannelsShown;
    int stripW = area.getWidth() / visibleCount;

    for (int i = 0; i < GOMBESMixAudioProcessor::numChannels; ++i)
    {
        if (! isChannelVisible (i))
            continue;

        auto col = area.removeFromLeft (stripW).reduced (2);
        strips[i].nameLabel.setBounds (col.removeFromTop (20));
        col.removeFromTop (2);
        strips[i].inBox.setBounds (col.removeFromTop (20));
        col.removeFromTop (2);
        strips[i].outBox.setBounds (col.removeFromTop (20));
        col.removeFromTop (3);
        strips[i].selectBtn.setBounds (col.removeFromTop (20));
        col.removeFromTop (2);

        auto smRow = col.removeFromTop (20);
        strips[i].soloBtn.setBounds (smRow.removeFromLeft (smRow.getWidth() / 2).reduced (1));
        strips[i].muteBtn.setBounds (smRow.reduced (1));
        col.removeFromTop (4);

        strips[i].fader.setBounds (col.withTrimmedRight (10));
    }
}
