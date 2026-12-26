#pragma once

#include "engine/Engine.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <mutex>
#include <optional>

namespace gs2
{
    // Owns the non-parameter parts of the patch that live in the plugin state:
    // the modulation routings and the drawn LFO shapes. Edits go through the
    // UndoManager; every change is compiled into a flat table and handed to the
    // audio thread through a lock-free buffer.
    class ModulationState : private juce::ValueTree::Listener
    {
    public:
        ModulationState (juce::AudioProcessorValueTreeState& state, juce::UndoManager& undo, Engine& engine);
        ~ModulationState() override;

        // Call after the APVTS state tree was created or replaced
        void attach();

        // --- Routings (message thread) ---------------------------------------
        // Creates the routing if needed. Returns false when the table is full or
        // the destination cannot be modulated.
        bool setDepth (Src source, P dest, float depth);
        void remove (Src source, P dest);
        void setBipolar (Src source, P dest, bool bipolar);
        void setBypassed (Src source, P dest, bool bypassed);
        void clearAll();

        juce::var routingsAsVar() const;

        // --- LFO shapes --------------------------------------------------------
        void setLfoShape (int lfo, const LfoShape& shape);
        LfoShape getLfoShape (int lfo) const;
        juce::var lfoShapesAsVar() const;

        // Bumped on every change (any thread); the UI polls these
        std::atomic<uint32_t> routingsVersion { 0 };
        std::atomic<uint32_t> lfoShapesVersion { 0 };

        static const juce::Identifier modsType, modType, lfosType, lfoType;

    private:
        juce::ValueTree findRouting (Src source, P dest) const;
        void publishRoutings();
        void publishLfoTables();

        void valueTreePropertyChanged (juce::ValueTree& tree, const juce::Identifier& property) override;
        void valueTreeChildAdded (juce::ValueTree& parent, juce::ValueTree& child) override;
        void valueTreeChildRemoved (juce::ValueTree& parent, juce::ValueTree& child, int index) override;
        void valueTreeRedirected (juce::ValueTree& tree) override;
        void onTreeChanged (const juce::ValueTree& tree);

        juce::AudioProcessorValueTreeState& apvts;
        juce::UndoManager& undoManager;
        Engine& engine;
        juce::ValueTree mods, lfos;
        std::mutex publishLock; // writer side only: hosts may restore state off the message thread
    };
} // namespace gs2
