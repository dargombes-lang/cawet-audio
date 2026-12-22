#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"

class GOMBESMixAudioProcessorEditor : public juce::AudioProcessorEditor,
                                      private juce::Timer
{
public:
    explicit GOMBESMixAudioProcessorEditor(GOMBESMixAudioProcessor&);
    ~GOMBESMixAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    juce::File getExecutableDirectory() const;

    std::optional<juce::WebBrowserComponent::Resource> handleResourceRequest(const juce::String& url);

    GOMBESMixAudioProcessor& audioProcessor;

#if JUCE_WEB_BROWSER
    std::unique_ptr<juce::WebBrowserComponent> webView;
#endif
    bool initialPageLoaded = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GOMBESMixAudioProcessorEditor)
};
