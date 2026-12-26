#pragma once

#include "engine/Params.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace gs2
{
    // Maps MIDI controllers (CC 0-119, any channel) to parameters.
    //
    // The audio thread only reads the map and queues controller moves; the
    // message thread (drain(), on a timer) sets the parameters, so automation,
    // undo and the UI all follow as if the knob were dragged on screen. The map
    // is saved with the plugin state but not in presets: it belongs to your
    // controller, not to the sound.
    class MidiLearn
    {
    public:
        MidiLearn();

        // Audio thread
        void handleController (int cc, int value) noexcept;

        // Message thread
        void learn (P param);
        void cancel();
        void forget (P param);
        void drain (const std::function<void (P, float)>& setNormalised);

        int ccFor (P param) const noexcept;
        P learning() const noexcept { return static_cast<P> (learningParam.load()); }

        juce::var asVar() const;
        juce::ValueTree toTree() const;
        void fromTree (const juce::ValueTree& tree);

        static const juce::Identifier treeType;
        static constexpr int kNumCcs = 120; // 120-127 are channel mode messages

        // Bumped when the map or the learning state changes
        std::atomic<uint32_t> version { 0 };

    private:
        void assign (int cc, P param);

        std::array<std::atomic<int>, kNumCcs> ccToParam {};
        std::atomic<int> learningParam { static_cast<int> (P::Count) };

        struct Event
        {
            uint8_t cc = 0;
            uint8_t value = 0;
        };
        static constexpr int kQueueSize = 512;
        juce::AbstractFifo queue { kQueueSize };
        std::array<Event, kQueueSize> events {};
    };
} // namespace gs2
