#include "PluginEditor.h"

#include <GS2UiData.h>

namespace
{
    std::vector<std::byte> toBytes (const char* data, int size)
    {
        std::vector<std::byte> bytes (static_cast<size_t> (size));
        std::memcpy (bytes.data(), data, static_cast<size_t> (size));
        return bytes;
    }

    juce::String devServerUrl()
    {
       #if GS2_ALLOW_UI_DEV_SERVER
        return juce::SystemStats::getEnvironmentVariable ("GS2_UI_DEV_URL", {});
       #else
        return {};
       #endif
    }

    const juce::Colour kBackground { 0xff0e0d0c };
} // namespace

PluginEditor::PluginEditor (PluginProcessor& p)
    : AudioProcessorEditor (&p), processorRef (p), bridge (p)
{
    browser = std::make_unique<juce::WebBrowserComponent> (makeBrowserOptions());
    bridge.setBrowser (browser.get());
    bridge.onResizeRequest = [this] (int w, int h) {
        if (w > 0 && h > 0)
            setSize (w, h);
    };
    addAndMakeVisible (*browser);

    setResizable (true, true);
    setResizeLimits (kReferenceWidth / 2, kReferenceHeight / 2, kReferenceWidth * 3 / 2, kReferenceHeight * 3 / 2);
    if (auto* constrainer = getConstrainer())
        constrainer->setFixedAspectRatio (static_cast<double> (kReferenceWidth) / kReferenceHeight);
    setSize (processorRef.editorWidth, processorRef.editorHeight);

    const auto devUrl = devServerUrl();
    browser->goToURL (devUrl.isNotEmpty() ? devUrl : juce::WebBrowserComponent::getResourceProviderRoot());

    startTimerHz (60);
}

PluginEditor::~PluginEditor()
{
    stopTimer();
    bridge.setBrowser (nullptr);
}

juce::WebBrowserComponent::Options PluginEditor::makeBrowserOptions()
{
    auto options = juce::WebBrowserComponent::Options {}
                       .withBackend (juce::WebBrowserComponent::Options::Backend::webview2)
                       .withWinWebView2Options (juce::WebBrowserComponent::Options::WinWebView2 {}
                                                    .withBackgroundColour (kBackground)
                                                    .withUserDataFolder (juce::File::getSpecialLocation (juce::File::tempDirectory)
                                                                             .getChildFile ("GestureSynth2WebView")))
                       .withNativeIntegrationEnabled()
                       .withKeepPageLoadedWhenBrowserIsHidden()
                       .withEventListener (UiBridge::kEventFromUi, [this] (const juce::var& message) { bridge.handleMessage (message); })
                       .withResourceProvider ([this] (const juce::String& url) { return provideResource (url); });
    return options;
}

std::optional<juce::WebBrowserComponent::Resource> PluginEditor::provideResource (const juce::String& url)
{
    const auto path = url.upToFirstOccurrenceOf ("?", false, false);
    if (path == "/" || path == "/index.html" || path.isEmpty())
    {
        int size = 0;
        if (const auto* data = GS2UiData::getNamedResource ("index_html", size))
            return juce::WebBrowserComponent::Resource { toBytes (data, size), "text/html" };
    }
    return std::nullopt;
}

void PluginEditor::paint (juce::Graphics& g)
{
    g.fillAll (kBackground);
}

void PluginEditor::resized()
{
    browser->setBounds (getLocalBounds());
    processorRef.editorWidth = getWidth();
    processorRef.editorHeight = getHeight();
}

void PluginEditor::timerCallback()
{
    bridge.tick();
}
