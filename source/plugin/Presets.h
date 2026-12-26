#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

class PluginProcessor;

namespace gs2
{
    // Patches as files.
    //
    // A preset is a small JSON document (extension .gs2preset):
    //   { "format": "gesture-synth-2-preset", "version": 1,
    //     "name": "...", "category": "...",
    //     "params": { "<key>": <plain value>, ... },
    //     "mods":   [ { "src", "dst", "depth", "bipolar", "bypass" }, ... ],
    //     "lfos":   [ [[x, y, curve], ...] x4 ] }
    //
    // Values are plain (Hz, seconds, choice index...) so presets are readable and
    // survive range changes. Missing parameters take their defaults and unknown
    // keys are ignored, so old presets keep loading as parameters are added.
    //
    // Factory presets are embedded in the binary (assets/presets); user presets
    // live in userFolder(). Message thread only.
    struct PresetInfo
    {
        juce::String id; // "factory/<name>" or "user/<file name>"
        juce::String name;
        juce::String category;
        bool factory = false;
    };

    class PresetManager
    {
    public:
        explicit PresetManager (PluginProcessor& processor);

        static juce::File userFolder();
        static constexpr const char* kExtension = ".gs2preset";

        // Factory presets (in category order), then user presets by name
        std::vector<PresetInfo> list() const;

        bool load (const juce::String& id);
        void loadInit();
        // Saves the current patch as a user preset; returns its id, or empty on failure
        juce::String saveUser (const juce::String& name);
        bool remove (const juce::String& id);

        juce::var capture (const juce::String& name, const juce::String& category) const;
        bool apply (const juce::var& preset);

        juce::var asVar() const;

        juce::String getCurrentId() const { return currentId; }
        juce::String getCurrentName() const { return currentName; }
        void setCurrent (const juce::String& id, const juce::String& name);

        // Bumped whenever the list or the current preset changes; the UI bridge polls it
        std::atomic<uint32_t> version { 0 };

    private:
        struct Factory
        {
            PresetInfo info;
            juce::var data;
        };

        PluginProcessor& processor;
        std::vector<Factory> factory;
        juce::String currentId;
        juce::String currentName { "init" };
    };
} // namespace gs2
