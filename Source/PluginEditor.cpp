#include "PluginEditor.h"

GOMBESMixAudioProcessorEditor::GOMBESMixAudioProcessorEditor(GOMBESMixAudioProcessor& p)
    : AudioProcessorEditor(&p), audioProcessor(p)
{
    setSize(1280, 760);
    startTimerHz(10);
}

GOMBESMixAudioProcessorEditor::~GOMBESMixAudioProcessorEditor()
{
    stopTimer();

#if JUCE_WEB_BROWSER
    if (webView != nullptr)
    {
        removeChildComponent(webView.get());
        webView.reset();
    }
#endif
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
    if (webView == nullptr)
    {
        auto userDataFolder = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                                  .getChildFile("GOMBESMixPRO")
                                  .getChildFile("WebView2");
        userDataFolder.createDirectory();

        juce::WebBrowserComponent::Options options;

       #if JUCE_WINDOWS
        options = options
            .withBackend(juce::WebBrowserComponent::Options::Backend::webview2)
            .withWinWebView2Options(
                juce::WebBrowserComponent::Options::WinWebView2{}
                    .withUserDataFolder(userDataFolder)
                    .withBackgroundColour(juce::Colours::black));
       #endif

        webView = std::make_unique<juce::WebBrowserComponent>(options);
        webView->setBounds(getLocalBounds());
        addAndMakeVisible(*webView);
        return;
    }

    if (!initialPageLoaded)
    {
        auto htmlFile = getExecutableDirectory().getChildFile("index.html");
        if (htmlFile.existsAsFile())
        {
            auto url = juce::URL(htmlFile).toString(false);
            webView->goToURL(url);
            initialPageLoaded = true;
            stopTimer();
        }
    }
#endif
}

juce::File GOMBESMixAudioProcessorEditor::getExecutableDirectory() const
{
    return juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
}
