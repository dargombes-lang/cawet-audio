#pragma once

#include <JuceHeader.h>
#include <memory>
#include "PluginProcessor.h"

class GOMBESMixAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                             private juce::Timer
{
public:
    explicit GOMBESMixAudioProcessorEditor(GOMBESMixAudioProcessor&);
    ~GOMBESMixAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void initWebView();
    juce::File getExecutableDirectory() const;

    GOMBESMixAudioProcessor& audioProcessor;

#if JUCE_WEB_BROWSER
    std::unique_ptr<juce::WebBrowserComponent> webView;
#endif

    bool initialPageLoaded = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GOMBESMixAudioProcessorEditor)
};
