#include "PluginEditor.h"

#if CAWET_HAS_EMBEDDED_WEB
 #include "BinaryData.h"
#endif

namespace
{
    juce::String getMimeTypeForExtension(const juce::String& ext)
    {
        auto lower = ext.toLowerCase();
        if (lower == "html" || lower == "htm")   return "text/html; charset=utf-8";
        if (lower == "js" || lower == "mjs")     return "application/javascript; charset=utf-8";
        if (lower == "css")                    return "text/css; charset=utf-8";
        if (lower == "json")                   return "application/json; charset=utf-8";
        if (lower == "png")                    return "image/png";
        if (lower == "jpg" || lower == "jpeg") return "image/jpeg";
        if (lower == "svg")                    return "image/svg+xml";
        return "application/octet-stream";
    }

    std::vector<std::byte> toByteVector(const char* data, int size)
    {
        std::vector<std::byte> out;
        if (data != nullptr && size > 0)
        {
            out.resize(static_cast<size_t>(size));
            std::memcpy(out.data(), data, static_cast<size_t>(size));
        }
        return out;
    }
}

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

   #if JUCE_WINDOWS
    options = options
        .withBackend(juce::WebBrowserComponent::Options::Backend::webview2)
        .withWinWebView2Options(
            juce::WebBrowserComponent::Options::WinWebView2{}
                .withUserDataFolder(userDataFolder)
                .withBackgroundColour(juce::Colours::black));
   #endif

    options = options.withResourceProvider(
        [this](const juce::String& url) -> std::optional<juce::WebBrowserComponent::Resource>
        {
            auto clean = url.fromFirstOccurrenceOf("://", false, false)
                            .fromFirstOccurrenceOf("/", false, false)
                            .upToFirstOccurrenceOf("?", false, false);

            if (clean.isEmpty())
                clean = "index.html";

            clean = juce::URL::removeEscapeChars(clean);

            auto localFile = getExecutableDirectory().getChildFile(clean);
            if (localFile.existsAsFile())
            {
                juce::MemoryBlock mb;
                if (localFile.loadFileAsData(mb))
                {
                    std::vector<std::byte> bytes(mb.getSize());
                    if (mb.getSize() > 0)
                        std::memcpy(bytes.data(), mb.getData(), mb.getSize());

                    return juce::WebBrowserComponent::Resource{
                        std::move(bytes),
                        getMimeTypeForExtension(localFile.getFileExtension().fromFirstOccurrenceOf(".", false, false))
                    };
                }
            }

           #if CAWET_HAS_EMBEDDED_WEB
            if (clean == "index.html")
            {
                return juce::WebBrowserComponent::Resource{
                    toByteVector(CawetWebAssets::index_html, CawetWebAssets::index_htmlSize),
                    "text/html; charset=utf-8"
                };
            }
            if (clean == "app.js")
            {
                return juce::WebBrowserComponent::Resource{
                    toByteVector(CawetWebAssets::app_js, CawetWebAssets::app_jsSize),
                    "application/javascript; charset=utf-8"
                };
            }
            if (clean == "logo bintoro.jpg" || clean == "logo%20bintoro.jpg")
            {
                return juce::WebBrowserComponent::Resource{
                    toByteVector(CawetWebAssets::logo_bintoro_jpg, CawetWebAssets::logo_bintoro_jpgSize),
                    "image/jpeg"
                };
            }
           #endif

            return std::nullopt;
        });

    webView = std::make_unique<juce::WebBrowserComponent>(options);
    webView->setBounds(getLocalBounds());
    addAndMakeVisible(*webView);
#endif

    startTimerHz(5);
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
        webView->goToURL(juce::WebBrowserComponent::getResourceProviderRoot());
        initialPageLoaded = true;
        stopTimer();
    }
#endif
}

juce::File GOMBESMixAudioProcessorEditor::getExecutableDirectory() const
{
    return juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
}
