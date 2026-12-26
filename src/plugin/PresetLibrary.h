#pragma once

#include "Patch.h"

namespace gs
{
// Factory presets built into the plugin, plus the user's own folder of files.
class PresetLibrary
{
public:
    struct Entry
    {
        juce::String id; // "factory/dream-pwm" or "user/My Sound"
        juce::String name, category;
        bool factory = true;
    };

    PresetLibrary();

    void refresh(); // rereads the user folder
    const std::vector<Entry>& list() const { return entries; }

    bool load (const juce::String& id, Patch& result) const;
    // Saves under the patch's own name and returns its id, or an empty string on failure.
    juce::String save (const Patch&);
    bool remove (const juce::String& id); // user presets only, to the system's bin

    // The preset before or after this one in browsing order.
    juce::String neighbour (const juce::String& id, int step) const;

    static juce::File userFolder();

private:
    static juce::File userFile (const juce::String& id);

    std::vector<Entry> factoryEntries, entries;
};
} // namespace gs
