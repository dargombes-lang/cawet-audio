#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    juce::String guessMimeType(const juce::String& path)
    {
        auto lower = path.toLowerCase();
        if (lower.endsWith(".html") || lower.endsWith(".htm")) return "text/html; charset=utf-8";
        if (lower.endsWith(".js"))                           return "application/javascript; charset=utf-8";
        if (lower.endsWith(".css"))                          return "text/css; charset=utf-8";
        if (lower.endsWith(".jpg") || lower.endsWith(".jpeg")) return "image/jpeg";
        if (lower.endsWith(".png"))                          return "image/png";
        if (lower.endsWith(".svg"))                          return "image/svg+xml";
        if (lower.endsWith(".json"))                         return "application/json; charset=utf-8";
        return "application/octet-stream";
    }

    juce::File findExternalWebRoot()
    {
       auto exeDir = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
        juce::Array<juce::File> candidates = {
            exeDir,
            exeDir.getParentDirectory(),
            exeDir.getParentDirectory().getParentDirectory(),
            juce::File::getCurrentWorkingDirectory()
        };

        for (const auto& dir : candidates)
        {
            if (dir.getChildFile("index.html").existsAsFile())
                return dir;
        }
        return {};
    }
}

GOMBESMixAudioProcessorEditor::GOMBESMixAudioProcessorEditor(GOMBESMixAudioProcessor& p)
    : AudioProcessorEditor(&p), audioProcessor(p)
{
    externalWebRoot = findExternalWebRoot();
    setResizable(true, true);
    setResizeLimits(960, 600, 3840, 2160);
    setSize(1360, 820);

    setupWebBrowser();
    startTimerHz(30);
}

GOMBESMixAudioProcessorEditor::~GOMBESMixAudioProcessorEditor()
{
    stopTimer();
    webView.reset();
}

void GOMBESMixAudioProcessorEditor::setupWebBrowser()
{
    auto options = juce::WebBrowserComponent::Options{}
        .withBackend(juce::WebBrowserComponent::Options::Backend::webview2)
        .withWinWebView2Options(
            juce::WebBrowserComponent::Options::WinWebView2{}
                .withBackgroundColour(juce::Colours::black)
                .withUserDataFolder(
                    juce::File::getSpecialLocation(juce::File::tempDirectory)
                        .getChildFile("GOMBESMixPRO_WebView2")))
        .withNativeIntegrationEnabled()
        .withResourceProvider([this](const juce::String& url) {
            return handleResourceRequest(url);
        })
        .withEventListener("cawetBridge", [this](const juce::var& var) {
            handleWebMessage(var);
        });

    webView = std::make_unique<juce::WebBrowserComponent>(options);
    addAndMakeVisible(*webView);
    resized();

    webView->goToURL(juce::WebBrowserComponent::getResourceProviderRoot());
}

std::optional<juce::WebBrowserComponent::Resource>
GOMBESMixAudioProcessorEditor::handleResourceRequest(const juce::String& url)
{
    auto cleanPath = url.fromFirstOccurrenceOf("://", false, false);
    cleanPath = cleanPath.fromFirstOccurrenceOf("/", false, false);
    cleanPath = cleanPath.upToFirstOccurrenceOf("?", false, false);
    cleanPath = juce::URL::removeEscapeChars(cleanPath).trimCharactersAtStart("/");

    if (cleanPath.isEmpty())
        cleanPath = "index.html";

    // 1. Cek file lokal di folder sejajar .exe (memudahkan hot-reload)
    if (externalWebRoot.exists())
    {
        auto file = externalWebRoot.getChildFile(cleanPath);
        if (file.existsAsFile())
        {
            juce::MemoryBlock mb;
            if (file.loadFileAsData(mb))
            {
                std::vector<std::byte> data(mb.getSize());
                std::memcpy(data.data(), mb.getData(), mb.getSize());
                return juce::WebBrowserComponent::Resource{
                    std::move(data), guessMimeType(cleanPath)
                };
            }
        }
    }

#if CAWET_HAS_EMBEDDED_WEB
    // 2. Fallback ke BinaryData (CawetWebAssets)
    juce::String resourceName;
    if (cleanPath == "index.html")             resourceName = "index_html";
    else if (cleanPath == "app.js")            resourceName = "app_js";
    else if (cleanPath == "logo bintoro.jpg")  resourceName = "logo_bintoro_jpg";

    if (resourceName.isNotEmpty())
    {
        int size = 0;
        const char* raw = CawetWebAssets::getNamedResource(resourceName.toRawUTF8(), size);
        if (raw != nullptr && size > 0)
        {
            std::vector<std::byte> data(static_cast<size_t>(size));
            std::memcpy(data.data(), raw, static_cast<size_t>(size));
            return juce::WebBrowserComponent::Resource{
                std::move(data), guessMimeType(cleanPath)
            };
        }
    }
#endif

    return std::nullopt;
}

void GOMBESMixAudioProcessorEditor::handleWebMessage(const juce::var& payload)
{
    auto* obj = payload.getDynamicObject();
    if (obj == nullptr)
        return;

    const auto type = obj->getProperty("type").toString();

    if (type == "ready")
    {
        webReady = true;
        sendTelemetryToWeb();
    }
    else if (type == "bandGain")
    {
        int band = static_cast<int>(obj->getProperty("band"));
        float db = static_cast<float>(obj->getProperty("gain"));
        audioProcessor.setEqBandGain(band, db);
    }
    else if (type == "bandQ")
    {
        int band = static_cast<int>(obj->getProperty("band"));
        float q = static_cast<float>(obj->getProperty("q"));
        audioProcessor.setEqBandQ(band, q);
    }
    else if (type == "bandMute")
    {
        int band = static_cast<int>(obj->getProperty("band"));
        bool muted = static_cast<bool>(obj->getProperty("muted"));
        audioProcessor.setEqBandMute(band, muted);
    }
    else if (type == "masterGain")
    {
        float db = static_cast<float>(obj->getProperty("db"));
        bool muted = static_cast<bool>(obj->getProperty("muted"));
        audioProcessor.setFinalMaster(db, muted);
    }
    else if (type == "routing")
    {
        auto inputId = obj->getProperty("input").toString();
        auto outputId = obj->getProperty("output").toString();
        auto mode = obj->getProperty("channelMode").toString();
        audioProcessor.applyAsioRoutingFromUi(inputId, outputId, mode);
    }
    else if (type == "mic")
    {
        int ch = static_cast<int>(obj->getProperty("ch"));
        bool active = static_cast<bool>(obj->getProperty("active"));
        float gainDb = static_cast<float>(obj->getProperty("gainDb"));
        bool pad = static_cast<bool>(obj->getProperty("pad"));
        int monoMode = static_cast<int>(obj->getProperty("monoMode"));
        audioProcessor.setMicChannelState(ch, active, gainDb, pad, monoMode);
    }
}

void GOMBESMixAudioProcessorEditor::sendTelemetryToWeb()
{
    if (!webView || !webReady)
        return;

    auto telemetry = audioProcessor.getUiTelemetry();
    auto json = juce::JSON::toString(telemetry, true);
    webView->emitEventIfBrowserIsVisible("cawetTelemetry", telemetry);
    juce::ignoreUnused(json);
}

void GOMBESMixAudioProcessorEditor::timerCallback()
{
    sendTelemetryToWeb();
}

void GOMBESMixAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colours::black);
}

void GOMBESMixAudioProcessorEditor::resized()
{
    if (webView != nullptr)
        webView->setBounds(getLocalBounds());
}
