#pragma once

#include <JuceHeader.h>

class GOMBESMixAudioProcessor;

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
    void setupWebBrowser();
    void handleWebMessage(const juce::var& payload);
    void sendTelemetryToWeb();

    std::optional<juce::WebBrowserComponent::Resource>
        handleResourceRequest(const juce::String& url);

    GOMBESMixAudioProcessor& audioProcessor;

    std::unique_ptr<juce::WebBrowserComponent> webView;
    juce::File externalWebRoot;
    bool webReady = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GOMBESMixAudioProcessorEditor)
};
