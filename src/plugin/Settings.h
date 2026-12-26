#pragma once

#include <juce_data_structures/juce_data_structures.h>

namespace gs
{
// Where the synth keeps things on this computer: user presets and preferences.
// GS2_DATA_DIR overrides it, so tests never touch the real one.
juce::File dataFolder();

// Preferences shared by every instance: theme, window width, on-screen keys.
struct Settings
{
    static juce::var get (const juce::String& key, const juce::var& fallback);
    static void set (const juce::String& key, const juce::var& value);
};
} // namespace gs
