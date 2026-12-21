#include "PluginEditor.h"

GOMBESMixAudioProcessorEditor::GOMBESMixAudioProcessorEditor(GOMBESMixAudioProcessor& p)
    : AudioProcessorEditor(&p), audioProcessor(p)
{
    setSize(1280, 760);

#if JUCE_WEB_BROWSER
    auto options = juce::WebBrowserComponent::Options{}
        .withBackend(juce::WebBrowserComponent::Options::Backend::webview2);

    webView = std::make_unique<juce::WebBrowserComponent>(options);
    addAndMakeVisible(*webView);

    auto htmlFile = getExecutableDirectory().getChildFile("index.html");
    if (htmlFile.existsAsFile())
    {
        webView->goToURL("file:///" + htmlFile.getFullPathName().replace("\\", "/"));
        initialPageLoaded = true;
    }
#endif

    startTimerHz(30);
}

GOMBESMixAudioProcessorEditor::~GOMBESMixAudioProcessorEditor()
{
    stopTimer();
}

void GOMBESMixAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colours::black);
}

void GOMBESMixAudioProcessorEditor::resized()
{
#if JUCE_WEB_BROWSER
    if (webView != nullptr)
        webView->setBounds(getLocalBounds());
#endif
}

void GOMBESMixAudioProcessorEditor::timerCallback()
{
#if JUCE_WEB_BROWSER
    if (!initialPageLoaded && webView != nullptr)
    {
        auto htmlFile = getExecutableDirectory().getChildFile("index.html");
        if (htmlFile.existsAsFile())
        {
            webView->goToURL("file:///" + htmlFile.getFullPathName().replace("\\", "/"));
            initialPageLoaded = true;
        }
    }
#endif
}

juce::File GOMBESMixAudioProcessorEditor::getExecutableDirectory() const
{
    return juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
}
