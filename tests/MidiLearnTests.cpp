#include "PluginProcessor.h"

#include <catch2/catch_test_macros.hpp>

namespace
{
    void sendCc (PluginProcessor& plugin, int cc, int value)
    {
        juce::AudioBuffer<float> buffer (2, 64);
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::controllerEvent (1, cc, value), 0);
        plugin.processBlock (buffer, midi);
        plugin.applyMidiLearn();
    }
} // namespace

TEST_CASE ("midi learn maps a controller to a parameter", "[plugin][midi]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (48000.0, 64);

    // Unmapped controllers leave parameters alone
    const float before = plugin.param (gs2::P::Cutoff)->getValue();
    sendCc (plugin, 21, 10);
    CHECK (std::abs (plugin.param (gs2::P::Cutoff)->getValue() - before) < 1.0e-6f);

    plugin.midiLearn.learn (gs2::P::Cutoff);
    CHECK (plugin.midiLearn.learning() == gs2::P::Cutoff);
    sendCc (plugin, 21, 64);
    CHECK (plugin.midiLearn.learning() == gs2::P::Count);
    CHECK (plugin.midiLearn.ccFor (gs2::P::Cutoff) == 21);
    CHECK (std::abs (plugin.param (gs2::P::Cutoff)->getValue() - 64.0f / 127.0f) < 1.0e-4f);

    sendCc (plugin, 21, 127);
    CHECK (std::abs (plugin.param (gs2::P::Cutoff)->getValue() - 1.0f) < 1.0e-4f);

    // Learning the same parameter again moves it to the new controller
    plugin.midiLearn.learn (gs2::P::Cutoff);
    sendCc (plugin, 22, 0);
    CHECK (plugin.midiLearn.ccFor (gs2::P::Cutoff) == 22);
    sendCc (plugin, 21, 127);
    CHECK (plugin.param (gs2::P::Cutoff)->getValue() < 1.0e-4f);

    // The map is saved with the plugin state
    juce::MemoryBlock block;
    plugin.getStateInformation (block);
    PluginProcessor restored;
    restored.setStateInformation (block.getData(), static_cast<int> (block.getSize()));
    CHECK (restored.midiLearn.ccFor (gs2::P::Cutoff) == 22);

    // ...and only once, however often the state is saved and restored
    restored.getStateInformation (block);
    PluginProcessor again;
    again.setStateInformation (block.getData(), static_cast<int> (block.getSize()));
    CHECK (again.midiLearn.ccFor (gs2::P::Cutoff) == 22);
    CHECK (again.apvts.state.getChildWithName (gs2::MidiLearn::treeType) == juce::ValueTree());

    plugin.midiLearn.forget (gs2::P::Cutoff);
    CHECK (plugin.midiLearn.ccFor (gs2::P::Cutoff) == -1);
}

TEST_CASE ("midi learn can be cancelled and ignores channel mode messages", "[plugin][midi]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (48000.0, 64);
    plugin.midiLearn.learn (gs2::P::Reso);
    sendCc (plugin, 123, 0); // all notes off: never learnable
    CHECK (plugin.midiLearn.learning() == gs2::P::Reso);
    plugin.midiLearn.cancel();
    sendCc (plugin, 30, 100);
    CHECK (plugin.midiLearn.ccFor (gs2::P::Reso) == -1);
}
