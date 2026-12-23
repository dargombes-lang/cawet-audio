#include "PluginEditor.h"

#if CAWET_HAS_EMBEDDED_WEB
 #include "BinaryData.h"
#endif

#include <cstring>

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

    juce::File resolveWebView2UserDataFolder()
    {
        auto primary = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                           .getChildFile("GOMBESMixPRO")
                           .getChildFile("WebView2");

        if (primary.createDirectory())
            return primary;

        auto fallback = juce::File::getSpecialLocation(juce::File::tempDirectory)
                            .getChildFile("GOMBESMixPRO_WV2");
        fallback.createDirectory();
        return fallback;
    }
}

GOMBESMixAudioProcessorEditor::GOMBESMixAudioProcessorEditor(GOMBESMixAudioProcessor& p)
    : AudioProcessorEditor(&p), audioProcessor(p)
{
    setSize(1280, 760);

#if JUCE_WEB_BROWSER
    juce::Component::SafePointer<GOMBESMixAudioProcessorEditor> safeThis(this);
    juce::MessageManager::callAsync([safeThis]()
    {
        if (safeThis == nullptr)
            return;

        safeThis->initWebView();
    });
#endif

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

void GOMBESMixAudioProcessorEditor::initWebView()
{
#if JUCE_WEB_BROWSER
    if (webView != nullptr)
        return;

    const auto userDataFolder = resolveWebView2UserDataFolder();

    juce::WebBrowserComponent::Options options;

   #if JUCE_WINDOWS
    options = options
        .withBackend(juce::WebBrowserComponent::Options::Backend::webview2)
        .withWinWebView2Options(
            juce::WebBrowserComponent::Options::WinWebView2{}
                .withUserDataFolder(userDataFolder)
                .withBackgroundColour(juce::Colours::black));
   #endif

    options = options
        .withEventListener("cawetBridge", [this](const juce::var& payload)
        {
            if (auto* obj = payload.getDynamicObject())
            {
                const auto type = obj->getProperty("type").toString();

                if (type == "ready")
                {
                    initialPageLoaded = true;
                }
                else if (type == "bandGain")
                {
                    audioProcessor.setEqBandGain(
                        static_cast<int>(obj->getProperty("band")),
                        static_cast<float>(obj->getProperty("gain")));
                }
                else if (type == "bandQ")
                {
                    audioProcessor.setEqBandQ(
                        static_cast<int>(obj->getProperty("band")),
                        static_cast<float>(obj->getProperty("q")));
                }
                else if (type == "bandMute")
                {
                    audioProcessor.setEqBandMute(
                        static_cast<int>(obj->getProperty("band")),
                        static_cast<bool>(obj->getProperty("muted")));
                }
                else if (type == "masterGain")
                {
                    audioProcessor.setFinalMaster(
                        static_cast<float>(obj->getProperty("db")),
                        static_cast<bool>(obj->getProperty("muted")));
                }
                else if (type == "routing")
                {
                    audioProcessor.applyAsioRoutingFromUi(
                        obj->getProperty("input").toString(),
                        obj->getProperty("output").toString(),
                        obj->getProperty("channelMode").toString());
                }
                else if (type == "mic")
                {
                    audioProcessor.setMicChannelState(
                        static_cast<int>(obj->getProperty("ch")),
                        static_cast<bool>(obj->getProperty("active")),
                        static_cast<float>(obj->getProperty("gainDb")),
                        static_cast<bool>(obj->getProperty("pad")),
                        static_cast<int>(obj->getProperty("monoMode")));
                }
                else if (type == "testTone")
                {
                    audioProcessor.setTestToneActive(static_cast<bool>(obj->getProperty("active")));
                }
            }
        })
        .withResourceProvider(
            [this](const juce::String& url) -> std::optional<juce::WebBrowserComponent::Resource>
            {
                auto clean = url.fromFirstOccurrenceOf("://", false, false)
                                .fromFirstOccurrenceOf("/", false, false)
                                .upToFirstOccurrenceOf("?", false, false);

                if (clean.isEmpty())
                    clean = "index.html";

                clean = juce::URL::removeEscapeChars(clean);

                const auto localFile = getExecutableDirectory().getChildFile(clean);
                if (localFile.existsAsFile())
                {
                    juce::MemoryBlock mb;
                    if (localFile.loadFileAsData(mb))
                    {
                        std::vector<std::byte> bytes(mb.getSize());
                        if (mb.getSize() > 0)
                            std::memcpy(bytes.data(), mb.getData(), mb.getSize());

                        const auto ext = localFile.getFileExtension().fromFirstOccurrenceOf(".", false, false);
                        return juce::WebBrowserComponent::Resource{
                            std::move(bytes),
                            getMimeTypeForExtension(ext)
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

    auto created = std::make_unique<juce::WebBrowserComponent>(options);
    created->setBounds(getLocalBounds());
    addAndMakeVisible(*created);
    created->goToURL(juce::WebBrowserComponent::getResourceProviderRoot());
    webView = std::move(created);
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
    if (webView == nullptr || !initialPageLoaded)
        return;

    webView->emitEventIfBrowserIsVisible("cawetTelemetry", audioProcessor.getUiTelemetry());
#endif
}

juce::File GOMBESMixAudioProcessorEditor::getExecutableDirectory() const
{
    return juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
}
