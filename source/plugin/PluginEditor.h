#pragma once

#include "PluginProcessor.h"
#include "UiBridge.h"

#include <juce_gui_extra/juce_gui_extra.h>

// The editor is a single WebView hosting the UI in ui/. The UI scales itself to
// the window; the window keeps a fixed 16:10 aspect ratio.
class PluginEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit PluginEditor (PluginProcessor&);
    ~PluginEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int kReferenceWidth = 1600;
    static constexpr int kReferenceHeight = 1000;

private:
    void timerCallback() override;
    std::optional<juce::WebBrowserComponent::Resource> provideResource (const juce::String& url);
    juce::WebBrowserComponent::Options makeBrowserOptions();

    PluginProcessor& processorRef;
    UiBridge bridge;
    std::unique_ptr<juce::WebBrowserComponent> browser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginEditor)
};
