#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    class PluginEditorWindow : public juce::DocumentWindow
    {
    public:
        PluginEditorWindow (const juce::String& name, juce::AudioProcessorEditor* editor)
            : DocumentWindow (name, juce::Colours::darkgrey, DocumentWindow::closeButton)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (editor, true);
            setResizable (true, false);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }

        void closeButtonPressed() override
        {
            delete this;
        }
    };

    const juce::StringArray kMatrixRowNames {
        "Application Playback 1", "Application Playback 2", "Application Playback 3", "Application Playback 4",
        "Device Input 1",         "Device Input 2",         "Device Input 3",         "Device Input 4",
        "Virtual Playback 1",     "Virtual Playback 2",     "Virtual Playback 3",     "Virtual Playback 4",
        "Virtual Playback 5",     "Virtual Playback 6",     "Virtual Playback 7",     "Virtual Playback 8",
        "Virtual Playback 9",     "Virtual Playback 10",    "Virtual Playback 11",    "Virtual Playback 12"
    };

    const juce::StringArray kMatrixColNames {
        "Device\nOutput 1",       "Device\nOutput 2",       "Device\nOutput 3",       "Device\nOutput 4",
        "App\nRecording 1",       "App\nRecording 2",       "App\nRecording 3",       "App\nRecording 4",
        "Virtual\nRecording 1",   "Virtual\nRecording 2",   "Virtual\nRecording 3",   "Virtual\nRecording 4",
        "Virtual\nRecording 5",   "Virtual\nRecording 6",   "Virtual\nRecording 7",   "Virtual\nRecording 8",
        "Virtual\nRecording 9",   "Virtual\nRecording 10",  "Virtual\nRecording 11",  "Virtual\nRecording 12"
    };
}

GOMBESMixAudioProcessorEditor::GOMBESMixAudioProcessorEditor (GOMBESMixAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    const juce::StringArray names {
        "DEV IN 1 (VOK)", "DEV IN 2 (INST)", "APP PLAY 1+2", "VIRT PLAY 1+2",
        "EXTRA 1", "EXTRA 2", "EXTRA 3", "EXTRA 4", "EXTRA 5",
        "REVERB", "DELAY", "HARMONY",
        "VOCAL SUB", "MUSIC SUB", "STREAM BUS", "MASTER"
    };

    const juce::StringArray inChoices {
        "Device Input 1", "Device Input 2", "Device Input 3", "Device Input 4",
        "Device Input 1+2", "Device Input 3+4",
        "App Playback 1+2", "Virtual Play 1+2", "Virtual Play 3+4", "Virtual Play 7+8",
        "OFF"
    };

    const juce::StringArray outChoices {
        "MASTER (Dev Out 1+2)", "BUS 1 (Vocal Sub)", "BUS 2 (Music Sub)", "BUS 3 (Stream Bus)",
        "Device Out 1+2", "Device Out 3+4", "Virtual Rec 1+2", "Virtual Rec 7+8", "ALL OUT"
    };

    for (int i = 0; i < GOMBESMixAudioProcessor::numChannels; ++i)
    {
        auto idStr = juce::String (i + 1);
        auto& st = strips[i];

        st.nameLabel.setText (names[i], juce::dontSendNotification);
        st.nameLabel.setJustificationType (juce::Justification::centred);
        st.nameLabel.setColour (juce::Label::textColourId, juce::Colours::white);

        if (i >= 9 && i <= 11)
            st.nameLabel.setColour (juce::Label::backgroundColourId, juce::Colour (0xff2b1e4a));
        else if (i >= 12 && i <= 14)
            st.nameLabel.setColour (juce::Label::backgroundColourId, juce::Colour (0xff123842));
        else if (i >= 4 && i <= 8)
            st.nameLabel.setColour (juce::Label::backgroundColourId, juce::Colour (0xff2a2f3a));
        else
            st.nameLabel.setColour (juce::Label::backgroundColourId, juce::Colour (0xff0d0f14));

        addAndMakeVisible (st.nameLabel);

        st.inBox.addItemList (inChoices, 1);
        st.inBox.setEnabled (i < 9);
        addAndMakeVisible (st.inBox);

        st.outBox.addItemList (outChoices, 1);
        addAndMakeVisible (st.outBox);

        st.gainLbl.setText ("GAIN", juce::dontSendNotification);
        st.gainLbl.setJustificationType (juce::Justification::centred);
        st.gainLbl.setFont (juce::FontOptions (9.5f, juce::Font::bold));
        st.gainLbl.setColour (juce::Label::textColourId, juce::Colours::orange);
        addAndMakeVisible (st.gainLbl);

        st.gainKnob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        st.gainKnob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        st.gainKnob.setPopupDisplayEnabled (true, false, this);
        st.gainKnob.setColour (juce::Slider::rotarySliderFillColourId, juce::Colours::orange);
        addAndMakeVisible (st.gainKnob);

        st.panLbl.setText ("PAN", juce::dontSendNotification);
        st.panLbl.setJustificationType (juce::Justification::centred);
        st.panLbl.setFont (juce::FontOptions (9.5f, juce::Font::bold));
        st.panLbl.setColour (juce::Label::textColourId, juce::Colours::cyan);
        addAndMakeVisible (st.panLbl);

        st.panKnob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        st.panKnob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        st.panKnob.setPopupDisplayEnabled (true, false, this);
        st.panKnob.setColour (juce::Slider::rotarySliderFillColourId, juce::Colours::cyan);
        addAndMakeVisible (st.panKnob);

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

        st.inAttach        = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (audioProcessor.apvts, "in_" + idStr, st.inBox);
        st.outAttach       = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (audioProcessor.apvts, "out_" + idStr, st.outBox);
        st.stripGainAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>   (audioProcessor.apvts, "gain_" + idStr, st.gainKnob);
        st.stripPanAttach  = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>   (audioProcessor.apvts, "pan_" + idStr, st.panKnob);
        st.faderAttach     = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>   (audioProcessor.apvts, "fader_" + idStr, st.fader);
        st.soloAttach      = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>   (audioProcessor.apvts, "solo_" + idStr, st.soloBtn);
        st.muteAttach      = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>   (audioProcessor.apvts, "mute_" + idStr, st.muteBtn);
    }

    // 20 Fader Output TUSBAudio Routing Matrix
    for (int c = 0; c < GOMBESMixAudioProcessor::matrixSize; ++c)
    {
        auto& f = matrixColFaders[c];
        f.setSliderStyle (juce::Slider::LinearVertical);
        f.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        f.setRange (0.0, 1.5, 0.01);
        f.setValue (1.0, juce::dontSendNotification);
        f.setColour (juce::Slider::thumbColourId, juce::Colour (0xff1565c0));
        f.onValueChange = [this, c]
        {
            audioProcessor.setMatrixOutputGain (c, static_cast<float> (matrixColFaders[c].getValue()));
        };
        addChildComponent (f);
    }

    matrixToggleBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff00b0ff));
    matrixToggleBtn.onClick = [this] { toggleMatrixView(); };
    addAndMakeVisible (matrixToggleBtn);

    matrixResetBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff455a64));
    matrixResetBtn.onClick = [this]
    {
        audioProcessor.resetDefaultTUSBAudioMatrix();
        for (int c = 0; c < GOMBESMixAudioProcessor::matrixSize; ++c)
            matrixColFaders[c].setValue (1.0, juce::dontSendNotification);
        repaint();
    };
    addChildComponent (matrixResetBtn);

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

    scanVstBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff6a1b9a));
    scanVstBtn.onClick = [this]
    {
        audioProcessor.scanSystemVST3Plugins();
        juce::AlertWindow::showMessageBoxAsync (
            juce::AlertWindow::InfoIcon,
            "Scan VST3 Selesai",
            "Ditemukan " + juce::String (audioProcessor.knownPlugins.getNumTypes()) + " plugin VST3 di sistem.");
    };
    addAndMakeVisible (scanVstBtn);

    auto setupKnob = [this] (juce::Slider& k, juce::Label& lbl, const juce::String& title)
    {
        k.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 48, 15);
        addAndMakeVisible (k);

        lbl.setText (title, juce::dontSendNotification);
        lbl.setJustificationType (juce::Justification::centred);
        lbl.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        lbl.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
        addAndMakeVisible (lbl);
    };

    setupKnob (gainKnob, gainLbl, "GAIN");
    setupKnob (panKnob,  panLbl,  "PAN");
    setupKnob (fx1Knob,  fx1Lbl,  "SEND REV");
    setupKnob (fx2Knob,  fx2Lbl,  "SEND DLY");
    setupKnob (fx3Knob,  fx3Lbl,  "SEND HRM");

    addAndMakeVisible (eqOnBtn);

    const juce::StringArray bandTitles { "LOW (Hz/dB)", "LO-MID", "HI-MID", "HIGH (Hz/dB)" };
    for (int b = 0; b < 4; ++b)
    {
        eqBandLabels[b].setText (bandTitles[b], juce::dontSendNotification);
        eqBandLabels[b].setJustificationType (juce::Justification::centred);
        eqBandLabels[b].setFont (juce::FontOptions (11.0f, juce::Font::bold));
        eqBandLabels[b].setColour (juce::Label::textColourId, juce::Colours::cyan);
        addAndMakeVisible (eqBandLabels[b]);

        eqGainKnobs[b].setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        eqGainKnobs[b].setTextBoxStyle (juce::Slider::TextBoxBelow, false, 46, 14);
        eqGainKnobs[b].setColour (juce::Slider::rotarySliderFillColourId, juce::Colours::cyan);
        addAndMakeVisible (eqGainKnobs[b]);

        eqFreqKnobs[b].setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        eqFreqKnobs[b].setTextBoxStyle (juce::Slider::TextBoxBelow, false, 46, 14);
        eqFreqKnobs[b].setColour (juce::Slider::rotarySliderFillColourId, juce::Colours::orange);
        addAndMakeVisible (eqFreqKnobs[b]);
    }

    for (int s = 0; s < 10; ++s)
    {
        insertButtons[s].onClick = [this, s] { handleInsertSlotClick (s); };
        addAndMakeVisible (insertButtons[s]);
    }

    selectChannel (0);
    setSize (1320, 860);
    updateChannelVisibility();
    startTimerHz (30);
}

GOMBESMixAudioProcessorEditor::~GOMBESMixAudioProcessorEditor()
{
    stopTimer();
}

void GOMBESMixAudioProcessorEditor::toggleMatrixView()
{
    showMatrixView = ! showMatrixView;
    matrixToggleBtn.setButtonText (showMatrixView ? "KEMBALI KE MIXER" : "ROUTING MATRIX (20x20)");
    matrixToggleBtn.setColour (juce::TextButton::buttonColourId,
                               showMatrixView ? juce::Colour (0xff00c853) : juce::Colour (0xff00b0ff));
    matrixResetBtn.setVisible (showMatrixView);
    updateChannelVisibility();
}

void GOMBESMixAudioProcessorEditor::refreshInsertButtons()
{
    for (int s = 0; s < 10; ++s)
    {
        auto pName = audioProcessor.getInsertSlotName (selectedChannel, s);
        bool occupied = (audioProcessor.getInsertPlugin (selectedChannel, s) != nullptr);
        insertButtons[s].setButtonText ("INS " + juce::String (s + 1) + ": " + pName);
        insertButtons[s].setColour (juce::TextButton::buttonColourId,
                                    occupied ? juce::Colour (0xff1565c0) : juce::Colour (0xff1f242e));
    }
}

void GOMBESMixAudioProcessorEditor::handleInsertSlotClick (int slotIndex)
{
    juce::PopupMenu menu;
    auto* existing = audioProcessor.getInsertPlugin (selectedChannel, slotIndex);

    if (existing != nullptr)
    {
        menu.addItem (juce::PopupMenu::Item ("Buka Tampilan Plugin (" + existing->getName() + ")").setID (1));
        menu.addItem (juce::PopupMenu::Item ("Hapus Plugin dari Slot " + juce::String (slotIndex + 1)).setID (2));
        menu.addSeparator();
    }

    auto types = audioProcessor.knownPlugins.getTypes();
    if (types.isEmpty())
    {
        menu.addItem (juce::PopupMenu::Item ("Belum ada VST3 terdeteksi - Klik SCAN VST3 di atas").setID (99));
    }
    else
    {
        for (int i = 0; i < types.size(); ++i)
        {
            juce::String label = "Muat: " + types[i].name + " (" + types[i].manufacturerName + ")";
            menu.addItem (juce::PopupMenu::Item (label).setID (100 + i));
        }
    }

    menu.showMenuAsync (juce::PopupMenu::Options(), [this, slotIndex] (int result)
    {
        if (result == 1)
        {
            if (auto* plug = audioProcessor.getInsertPlugin (selectedChannel, slotIndex))
                if (auto* ed = plug->createEditorAndMakeActive())
                    new PluginEditorWindow (plug->getName(), ed);
        }
        else if (result == 2)
        {
            audioProcessor.removeInsertPlugin (selectedChannel, slotIndex);
            refreshInsertButtons();
        }
        else if (result == 99)
        {
            audioProcessor.scanSystemVST3Plugins();
            refreshInsertButtons();
        }
        else if (result >= 100)
        {
            auto types = audioProcessor.knownPlugins.getTypes();
            int pluginIdx = result - 100;
            if (juce::isPositiveAndBelow (pluginIdx, types.size()))
            {
                audioProcessor.loadInsertPlugin (selectedChannel, slotIndex, types[pluginIdx]);
                refreshInsertButtons();
            }
        }
    });
}

bool GOMBESMixAudioProcessorEditor::isChannelVisible (int index) const
{
    if (showMatrixView)
        return false;

    if (index >= 4 && index <= 8)
        return (index - 4) < extraChannelsShown;
    return true;
}

void GOMBESMixAudioProcessorEditor::updateChannelVisibility()
{
    addChBtn.setVisible (! showMatrixView);
    remChBtn.setVisible (! showMatrixView);
    addChBtn.setButtonText ("+ TAMBAH CH (" + juce::String (extraChannelsShown) + "/5)");
    addChBtn.setEnabled (extraChannelsShown < 5);
    remChBtn.setEnabled (extraChannelsShown > 0);

    for (int i = 0; i < GOMBESMixAudioProcessor::numChannels; ++i)
    {
        bool vis = isChannelVisible (i);
        strips[i].nameLabel.setVisible (vis);
        strips[i].inBox.setVisible (vis);
        strips[i].outBox.setVisible (vis);
        strips[i].gainLbl.setVisible (vis);
        strips[i].gainKnob.setVisible (vis);
        strips[i].panLbl.setVisible (vis);
        strips[i].panKnob.setVisible (vis);
        strips[i].selectBtn.setVisible (vis);
        strips[i].soloBtn.setVisible (vis);
        strips[i].muteBtn.setVisible (vis);
        strips[i].fader.setVisible (vis);
    }

    for (int c = 0; c < GOMBESMixAudioProcessor::matrixSize; ++c)
        matrixColFaders[c].setVisible (showMatrixView);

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
    fx3Attach.reset();
    eqOnAttach.reset();

    for (int b = 0; b < 4; ++b)
    {
        eqGainAttaches[b].reset();
        eqFreqAttaches[b].reset();
    }

    gainAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (audioProcessor.apvts, "gain_" + idStr, gainKnob);
    panAttach  = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (audioProcessor.apvts, "pan_"  + idStr, panKnob);
    fx1Attach  = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (audioProcessor.apvts, "fx1_"  + idStr, fx1Knob);
    fx2Attach  = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (audioProcessor.apvts, "fx2_"  + idStr, fx2Knob);
    fx3Attach  = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (audioProcessor.apvts, "fx3_"  + idStr, fx3Knob);
    eqOnAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (audioProcessor.apvts, "eq_on_" + idStr, eqOnBtn);

    for (int b = 0; b < 4; ++b)
    {
        auto bNum = juce::String (b + 1);
        eqGainAttaches[b] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (audioProcessor.apvts, "eq" + bNum + "_g_" + idStr, eqGainKnobs[b]);
        eqFreqAttaches[b] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (audioProcessor.apvts, "eq" + bNum + "_f_" + idStr, eqFreqKnobs[b]);
    }

    for (int i = 0; i < GOMBESMixAudioProcessor::numChannels; ++i)
        strips[i].selectBtn.setColour (juce::TextButton::buttonColourId,
                                       i == index ? juce::Colour (0xff00c853) : juce::Colour (0xff232834));

    refreshInsertButtons();
    repaint();
}

void GOMBESMixAudioProcessorEditor::timerCallback()
{
    for (int i = 0; i < GOMBESMixAudioProcessor::numChannels; ++i)
        strips[i].meterLevel = audioProcessor.channelLevels[i].load();
    repaint();
}

void GOMBESMixAudioProcessorEditor::mouseDown (const juce::MouseEvent& e)
{
    if (showMatrixView && matrixGridBounds.contains (e.getPosition()))
    {
        int cellW = matrixGridBounds.getWidth()  / GOMBESMixAudioProcessor::matrixSize;
        int cellH = matrixGridBounds.getHeight() / GOMBESMixAudioProcessor::matrixSize;
        if (cellW > 0 && cellH > 0)
        {
            int col = (e.x - matrixGridBounds.getX()) / cellW;
            int row = (e.y - matrixGridBounds.getY()) / cellH;
            audioProcessor.toggleMatrixCell (row, col);
            repaint();
        }
    }
}

void GOMBESMixAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff0c0e12));

    auto rackArea = getLocalBounds().removeFromTop (245).reduced (6);
    g.setColour (juce::Colour (0xff171a21));
    g.fillRoundedRectangle (rackArea.toFloat(), 6.0f);
    g.setColour (juce::Colour (0xff343b48));
    g.drawRoundedRectangle (rackArea.toFloat(), 6.0f, 1.5f);

    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (17.0f, juce::Font::bold));
    g.drawText ("GOMBESMix PRO  |  TUSBAUDIO MIDIPLUS 4 PRO OTG", rackArea.reduced (12, 8), juce::Justification::topLeft);

    g.setColour (juce::Colour (0xffff2a2a));
    g.setFont (juce::FontOptions (25.0f, juce::Font::bold));
    g.drawText ("CH " + juce::String (selectedChannel + 1).paddedLeft ('0', 2) + " (" + strips[selectedChannel].nameLabel.getText() + ")",
                rackArea.reduced (12, 30), juce::Justification::topLeft);

    g.setColour (juce::Colours::lightgrey);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText ("10 SLOT INSERT VST3 (Klik slot untuk Muat / Buka / Hapus Plugin):",
                rackArea.reduced (12, 64), juce::Justification::topLeft);

    if (showMatrixView)
    {
        // Gambar 20x20 Routing Matrix ala TUSBAudio Mixer Control
        auto matArea = getLocalBounds().withTrimmedTop (255).reduced (8);
        g.setColour (juce::Colour (0xffeaeaea));
        g.fillRect (matArea);

        int labelColW = 165;
        int bottomAreaH = 115;
        auto rowHeaderArea = matArea.removeFromLeft (labelColW).withTrimmedBottom (bottomAreaH);
        auto colFooterArea = matArea.removeFromBottom (bottomAreaH);
        matrixGridBounds = matArea;

        int cellW = matrixGridBounds.getWidth()  / GOMBESMixAudioProcessor::matrixSize;
        int cellH = matrixGridBounds.getHeight() / GOMBESMixAudioProcessor::matrixSize;

        // Label 20 Baris Sumber Input + Meter Bar Hijau di kiri
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        for (int r = 0; r < GOMBESMixAudioProcessor::matrixSize; ++r)
        {
            auto rRect = juce::Rectangle<int> (rowHeaderArea.getX(), matrixGridBounds.getY() + r * cellH, labelColW - 2, cellH);
            g.setColour (juce::Colour (0xfff5f5f5));
            g.fillRect (rRect);
            g.setColour (juce::Colours::grey);
            g.drawRect (rRect, 1);

            g.setColour (juce::Colours::black);
            g.drawText (kMatrixRowNames[r], rRect.reduced (4, 1), juce::Justification::topLeft);

            float lvl = juce::jlimit (0.0f, 1.0f, audioProcessor.matrixRowLevels[r].load());
            auto meterBg = rRect.removeFromBottom (4).reduced (2, 0);
            g.setColour (juce::Colours::darkgrey);
            g.fillRect (meterBg);
            g.setColour (juce::Colour (0xff00c853));
            g.fillRect (meterBg.withWidth (static_cast<int> (lvl * meterBg.getWidth())));
        }

        // Grid 20x20 Sel Hijau (100%) / Merah (0%)
        g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
        for (int r = 0; r < GOMBESMixAudioProcessor::matrixSize; ++r)
        {
            for (int c = 0; c < GOMBESMixAudioProcessor::matrixSize; ++c)
            {
                auto cell = juce::Rectangle<int> (matrixGridBounds.getX() + c * cellW,
                                                  matrixGridBounds.getY() + r * cellH,
                                                  cellW, cellH);
                bool active = audioProcessor.routingMatrix[r][c].load() > 0.5f;
                g.setColour (active ? juce::Colour (0xff00ff00) : juce::Colour (0xffff0000));
                g.fillRect (cell);
                g.setColour (juce::Colours::black);
                g.drawRect (cell, 1);
                g.drawText (active ? "100%" : "0%", cell, juce::Justification::centred);
            }
        }

        // Header Kolom Output & Level Meter Vertikal di sebelah Fader
        g.setFont (juce::FontOptions (8.5f, juce::Font::bold));
        for (int c = 0; c < GOMBESMixAudioProcessor::matrixSize; ++c)
        {
            auto cRect = juce::Rectangle<int> (matrixGridBounds.getX() + c * cellW, colFooterArea.getY(), cellW, colFooterArea.getHeight());
            g.setColour (juce::Colours::grey);
            g.drawRect (cRect, 1);
            g.setColour (juce::Colours::black);
            g.drawFittedText (kMatrixColNames[c], cRect.removeFromTop (28).reduced (1), juce::Justification::centred, 2);

            float lvl = juce::jlimit (0.0f, 1.0f, audioProcessor.matrixColLevels[c].load());
            auto mBar = cRect.removeFromLeft (10).reduced (2, 4);
            g.setColour (juce::Colours::darkgrey);
            g.fillRect (mBar);
            g.setColour (juce::Colour (0xff00a000));
            g.fillRect (mBar.removeFromBottom (static_cast<int> (lvl * mBar.getHeight())));
        }
        return;
    }

    // Mode Normal: Mixer Strips
    for (int i = 0; i < GOMBESMixAudioProcessor::numChannels; ++i)
    {
        if (! isChannelVisible (i))
            continue;

        auto stripBounds = strips[i].nameLabel.getBounds().getUnion (strips[i].fader.getBounds()).expanded (2);
        g.setColour (i == selectedChannel ? juce::Colour (0xff1d2432) : juce::Colour (0xff131720));
        g.fillRoundedRectangle (stripBounds.toFloat(), 4.0f);
        g.setColour (i == selectedChannel ? juce::Colour (0xff00c853) : juce::Colour (0xff262c3a));
        g.drawRoundedRectangle (stripBounds.toFloat(), 4.0f, 1.0f);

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
    auto topRack = area.removeFromTop (245).reduced (10, 8);

    auto leftRack = topRack.removeFromLeft (360);
    leftRack.removeFromTop (74);
    for (int r = 0; r < 5; ++r)
    {
        auto row = leftRack.removeFromTop (28);
        insertButtons[r].setBounds (row.removeFromLeft (row.getWidth() / 2).reduced (2));
        insertButtons[r + 5].setBounds (row.reduced (2));
    }

    auto eqRack = topRack.removeFromLeft (430).reduced (6, 0);
    auto eqHeader = eqRack.removeFromTop (24);
    eqOnBtn.setBounds (eqHeader.removeFromLeft (90));
    int bw = eqRack.getWidth() / 4;
    for (int b = 0; b < 4; ++b)
    {
        auto bCol = eqRack.removeFromLeft (bw).reduced (2);
        eqBandLabels[b].setBounds (bCol.removeFromTop (16));
        eqGainKnobs[b].setBounds (bCol.removeFromTop (92));
        eqFreqKnobs[b].setBounds (bCol);
    }

    auto rightControls = topRack.reduced (4, 0);
    auto btnRow1 = rightControls.removeFromTop (24);
    matrixToggleBtn.setBounds (btnRow1.removeFromLeft (btnRow1.getWidth() * 2 / 3).reduced (1));
    scanVstBtn.setBounds      (btnRow1.reduced (1));

    auto btnRow2 = rightControls.removeFromTop (24);
    if (showMatrixView)
    {
        matrixResetBtn.setBounds (btnRow2.reduced (1));
    }
    else
    {
        addChBtn.setBounds (btnRow2.removeFromLeft (btnRow2.getWidth() / 2).reduced (1));
        remChBtn.setBounds (btnRow2.reduced (1));
    }

    rightControls.removeFromTop (6);
    int kw = rightControls.getWidth() / 5;
    auto layoutKnob = [&] (juce::Slider& k, juce::Label& lbl)
    {
        auto slot = rightControls.removeFromLeft (kw).reduced (2);
        lbl.setBounds (slot.removeFromTop (16));
        k.setBounds (slot.removeFromTop (102));
    };
    layoutKnob (gainKnob, gainLbl);
    layoutKnob (panKnob,  panLbl);
    layoutKnob (fx1Knob,  fx1Lbl);
    layoutKnob (fx2Knob,  fx2Lbl);
    layoutKnob (fx3Knob,  fx3Lbl);

    if (showMatrixView)
    {
        auto matArea = getLocalBounds().withTrimmedTop (255).reduced (8);
        int labelColW = 165;
        int bottomAreaH = 115;
        matArea.removeFromLeft (labelColW);
        auto colFooterArea = matArea.removeFromBottom (bottomAreaH);
        int cellW = matArea.getWidth() / GOMBESMixAudioProcessor::matrixSize;

        for (int c = 0; c < GOMBESMixAudioProcessor::matrixSize; ++c)
        {
            auto cRect = juce::Rectangle<int> (matArea.getX() + c * cellW, colFooterArea.getY() + 28, cellW, bottomAreaH - 28);
            matrixColFaders[c].setBounds (cRect.withTrimmedLeft (10).reduced (2, 2));
        }
        return;
    }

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
        col.removeFromTop (4);

        auto potRow = col.removeFromTop (52);
        auto gainCol = potRow.removeFromLeft (potRow.getWidth() / 2);
        strips[i].gainLbl.setBounds  (gainCol.removeFromTop (12));
        strips[i].gainKnob.setBounds (gainCol);

        strips[i].panLbl.setBounds  (potRow.removeFromTop (12));
        strips[i].panKnob.setBounds (potRow);

        col.removeFromTop (4);
        strips[i].selectBtn.setBounds (col.removeFromTop (20));
        col.removeFromTop (2);

        auto smRow = col.removeFromTop (20);
        strips[i].soloBtn.setBounds (smRow.removeFromLeft (smRow.getWidth() / 2).reduced (1));
        strips[i].muteBtn.setBounds (smRow.reduced (1));

        col.removeFromTop (4);
        strips[i].fader.setBounds (col.withTrimmedRight (10));
    }
}
