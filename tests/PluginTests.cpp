#include "PluginProcessor.h"

#include <catch2/catch_test_macros.hpp>

TEST_CASE ("plugin instance", "[plugin]")
{
    PluginProcessor plugin;
    CHECK (plugin.getName() == "Gesture Synth 2");
    CHECK (plugin.acceptsMidi());
    CHECK (plugin.getProgramName (0).isNotEmpty());
    CHECK (plugin.getParameters().size() == gs2::kNumParams);
}

TEST_CASE ("state round-trips parameters and modulation", "[plugin]")
{
    PluginProcessor a;
    a.param (gs2::P::Cutoff)->setValueNotifyingHost (0.25f);
    a.modulation.setDepth (gs2::Src::Lfo2, gs2::P::OscPw, 0.4f);
    a.modulation.setLfoShape (1, gs2::lfoshapes::sawDown());

    juce::MemoryBlock block;
    a.getStateInformation (block);

    PluginProcessor b;
    b.setStateInformation (block.getData(), static_cast<int> (block.getSize()));
    CHECK (std::abs (b.param (gs2::P::Cutoff)->getValue() - 0.25f) < 1.0e-4f);
    const auto mods = b.modulation.routingsAsVar();
    REQUIRE (mods.size() == 1);
    CHECK (mods[0]["src"].toString() == "lfo2");
    CHECK (mods[0]["dst"].toString() == "oscPw");
    CHECK (b.modulation.getLfoShape (1).size() == gs2::lfoshapes::sawDown().size());
}

TEST_CASE ("processing silence without notes stays silent", "[plugin]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (48000.0, 512);
    juce::AudioBuffer<float> buffer (2, 512);
    juce::MidiBuffer midi;
    for (int i = 0; i < 10; ++i)
        plugin.processBlock (buffer, midi);
    CHECK (buffer.getMagnitude (0, 512) < 1.0e-6f);
}
