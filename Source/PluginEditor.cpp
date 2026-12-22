#include "PluginEditor.h"

GOMBESMixAudioProcessorEditor::GOMBESMixAudioProcessorEditor(GOMBESMixAudioProcessor& p)
    : AudioProcessorEditor(&p), audioProcessor(p)
{
    setSize(1280, 760);

#if JUCE_WEB_BROWSER
    auto userDataFolder = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                              .getChildFile("GOMBESMixPRO")
                              .getChildFile("WebView2");
    userDataFolder.createDirectory();

    juce::WebBrowserComponent::Options options;

   #if JUCE_WINDOWS && JUCE_USE_WIN_WEBVIEW2
    options = options
        .withBackend(juce::WebBrowserComponent::Options::Backend::webview2)
        .withWinWebView2Options(
            juce::WebBrowserComponent::Options::WinWebView2{}
                .withUserDataFolder(userDataFolder)
                .withBackgroundColour(juce::Colours::black));
   #endif

    webView = std::make_unique<juce::WebBrowserComponent>(options);
    addAndMakeVisible(*webView);
#endif

    startTimerHz(10);
}

GOMBESMixAudioProcessorEditor::~GOMBESMixAudioProcessorEditor()
{
    stopTimer();
    webView.reset();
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
            webView->goToURL(juce::URL(htmlFile).toString(false));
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
