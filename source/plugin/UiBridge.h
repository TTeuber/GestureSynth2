#pragma once

#include "PluginProcessor.h"

#include <juce_gui_extra/juce_gui_extra.h>

// Connects the web UI to the processor.
//
// JS -> C++: every message is a single event "gs" with an object { t: <type>, ... }.
// C++ -> JS: events "init", "values", "mods", "lfos", "presets", "midiMap" and "frame"
// (telemetry, base64 packed floats). See ui/src/bridge for the other side of the protocol.
class UiBridge final : private juce::AudioProcessorValueTreeState::Listener
{
public:
    explicit UiBridge (PluginProcessor& processor);
    ~UiBridge() override;

    void setBrowser (juce::WebBrowserComponent* browser);
    void handleMessage (const juce::var& message);

    // Called ~60 times a second on the message thread
    void tick();

    std::function<void (int width, int height)> onResizeRequest;

    static constexpr const char* kEventFromUi = "gs";

private:
    void parameterChanged (const juce::String& parameterID, float newValue) override;

    void sendInit();
    void sendDirtyValues();
    void sendRoutings();
    void sendLfoShapes();
    void sendPresets();
    void sendMidiMap();
    void sendFrame();
    void emit (const juce::String& eventId, const juce::var& payload);

    void setParameter (const juce::String& key, float normalised);
    void beginGesture (const juce::String& key);
    void endGesture (const juce::String& key);

    PluginProcessor& processor;
    juce::WebBrowserComponent* browser = nullptr;
    bool uiReady = false;

    std::array<std::atomic<bool>, gs2::kNumParams> dirty {};
    std::atomic<bool> anyDirty { false };
    uint32_t sentRoutingsVersion = 0;
    uint32_t sentLfoShapesVersion = 0;
    uint32_t sentPresetsVersion = 0;
    uint32_t sentMidiMapVersion = 0;
    uint32_t lastFrameCounter = 0;

    std::vector<float> frameBuffer;
};
