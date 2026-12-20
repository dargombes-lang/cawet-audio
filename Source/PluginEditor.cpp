#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
#if CAWET_HAS_EMBEDDED_WEB
    const char* findEmbeddedAsset(const juce::String& path, int& outSize)
    {
        auto clean = path.trimCharactersAtStart("/").toLowerCase();
        if (clean.isEmpty() || clean == "index.html")
            return CawetWebAssets::getNamedResource("index_html", outSize);
        if (clean == "app.js")
            return CawetWebAssets::getNamedResource("app_js", outSize);
        if (clean == "logo bintoro.jpg" || clean == "logo%20bintoro.jpg")
            return CawetWebAssets::getNamedResource("logo bintoro_jpg", outSize);
        return nullptr;
    }

    juce::String mimeTypeForPath(const juce::String& path)
    {
        auto lower = path.toLowerCase();
        if (lower.endsWith(".html") || lower.isEmpty()) return "text/html; charset=utf-8";
        if (lower.endsWith(".js")) return "application/javascript; charset=utf-8";
        if (lower.endsWith(".css")) return "text/css; charset=utf-8";
        if (lower.endsWith(".jpg") || lower.endsWith(".jpeg")) return "image/jpeg";
        if (lower.endsWith(".png")) return "image/png";
        return "application/octet-stream";
    }
#endif
}

GOMBESMixPROAudioProcessorEditor::GOMBESMixPROAudioProcessorEditor(GOMBESMixPROAudioProcessor& p)
    : AudioProcessorEditor(&p), audioProcessor(p)
{
    setSize(1100, 700);
    setResizable(true, true);

#if JUCE_WEB_BROWSER
    auto options = juce::WebBrowserComponent::Options {}
        .withBackend(juce::WebBrowserComponent::Options::Backend::webview2)
        .withWinWebView2Options(
            juce::WebBrowserComponent::Options::WinWebView2 {}
                .withUserDataFolder(
                    juce::File::getSpecialLocation(juce::File::tempDirectory)
                        .getChildFile("GOMBESMixPRO_WebView2")))
        .withResourceProvider([](const juce::String& url)
            -> std::optional<juce::WebBrowserComponent::Resource>
        {
#if CAWET_HAS_EMBEDDED_WEB
            auto cleanUrl = url.fromFirstOccurrenceOf("://", false, false);
            cleanUrl = cleanUrl.fromFirstOccurrenceOf("/", false, false);
            auto qIdx = cleanUrl.indexOfChar('?');
            if (qIdx >= 0)
                cleanUrl = cleanUrl.substring(0, qIdx);

            int size = 0;
            const char* data = findEmbeddedAsset(cleanUrl, size);
            if (data != nullptr && size > 0)
            {
                std::vector<std::byte> bytes(static_cast<size_t>(size));
                std::memcpy(bytes.data(), data, static_cast<size_t>(size));
                return juce::WebBrowserComponent::Resource {
                    std::move(bytes),
                    mimeTypeForPath(cleanUrl)
                };
            }
#endif
            return std::nullopt;
        });

    webView = std::make_unique<juce::WebBrowserComponent>(options);
    addAndMakeVisible(*webView);
#endif

    startTimerHz(30);
}

GOMBESMixPROAudioProcessorEditor::~GOMBESMixPROAudioProcessorEditor()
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

void GOMBESMixPROAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff121417));
}

void GOMBESMixPROAudioProcessorEditor::resized()
{
    auto area = getLocalBounds();
#if JUCE_WEB_BROWSER
    if (webView != nullptr)
        webView->setBounds(area);
#endif
}

void GOMBESMixPROAudioProcessorEditor::timerCallback()
{
#if JUCE_WEB_BROWSER
    if (webView == nullptr || !isShowing())
        return;

    if (!initialPageLoaded)
    {
        initialPageLoaded = true;
        auto localHtml = getExecutableDirectory().getChildFile("index.html");
        if (localHtml.existsAsFile())
            webView->goToURL(juce::URL(localHtml).toString(false));
        else
            webView->goToURL(webView->getResourceProviderRoot());
    }
#endif
}

juce::File GOMBESMixPROAudioProcessorEditor::getExecutableDirectory() const
{
    return juce::File::getSpecialLocation(juce::File::currentExecutableFile)
        .getParentDirectory();
}
