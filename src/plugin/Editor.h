#pragma once

#include "Processor.h"

#include <juce_gui_extra/juce_gui_extra.h>

namespace gs
{
// The window. Everything visible is the web page in ui/, which talks to the synth
// through the messages in Editor.cpp (documented in docs/architecture.md).
class Editor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit Editor (Processor&);
    ~Editor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    // For tests: whether the page has started and asked for its state.
    bool isPageReady() const { return pageReady; }
    juce::WebBrowserComponent& getBrowser() { return browser; }

private:
    void timerCallback() override;
    juce::WebBrowserComponent::Options makeOptions();
    void receive (const juce::var& message);
    juce::var call (const juce::String& name, const juce::var& argument);
    void send (const char* type, juce::DynamicObject::Ptr body);

    juce::var describePresets() const;
    juce::DynamicObject::Ptr describePatch() const;
    void sendPatchIfChanged();
    void sendParameterChanges();
    void sendMeters();
    void setShape (double aspect);

    Processor& processor;
    std::array<float, size_t (kNumParams)> sent {};
    int sentRevision = -1;
    juce::String sentPreset;
    bool sentEdited = false, pageReady = false;
    int frame = 0;
    std::array<bool, size_t (kNumParams)> gestures {};
    juce::WebBrowserComponent browser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Editor)
};
} // namespace gs
