#pragma once

#include <JuceHeader.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"

class GOMBESMixPROAudioProcessorEditor final
    : public juce::AudioProcessorEditor,
      private juce::Timer
{
public:
    explicit GOMBESMixPROAudioProcessorEditor(GOMBESMixPROAudioProcessor&);
    ~GOMBESMixPROAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    juce::File getExecutableDirectory() const;

    GOMBESMixPROAudioProcessor& audioProcessor;

#if JUCE_WEB_BROWSER
    std::unique_ptr<juce::WebBrowserComponent> webView;
#endif
    bool initialPageLoaded = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GOMBESMixPROAudioProcessorEditor)
};
