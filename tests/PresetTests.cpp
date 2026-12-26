#include "BinaryData.h"
#include "PluginProcessor.h"

#include <catch2/catch_test_macros.hpp>
#include <cmath>

namespace
{
    std::vector<juce::var> factoryPresetData()
    {
        std::vector<juce::var> out;
        for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
        {
            if (! juce::String (BinaryData::originalFilenames[i]).endsWith (gs2::PresetManager::kExtension))
                continue;
            int size = 0;
            const auto* data = BinaryData::getNamedResource (BinaryData::namedResourceList[i], size);
            out.push_back (juce::JSON::parse (juce::String::fromUTF8 (data, size)));
        }
        return out;
    }

    struct Level
    {
        float peak = 0.0f;
        float rms = 0.0f;
        bool finite = true;
    };

    // Plays a chord for `seconds` and measures the output
    Level play (PluginProcessor& plugin, std::initializer_list<int> notes, double seconds)
    {
        constexpr int block = 256;
        plugin.prepareToPlay (48000.0, block);
        juce::AudioBuffer<float> buffer (2, block);
        Level level;
        double sum = 0.0;
        long count = 0;
        const int blocks = static_cast<int> (seconds * 48000.0 / block);
        for (int b = 0; b < blocks; ++b)
        {
            juce::MidiBuffer midi;
            if (b == 2)
                for (int n : notes)
                    midi.addEvent (juce::MidiMessage::noteOn (1, n, 0.8f), 0);
            buffer.clear();
            plugin.processBlock (buffer, midi);
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < block; ++i)
                {
                    const float s = buffer.getSample (ch, i);
                    level.finite = level.finite && std::isfinite (s);
                    level.peak = std::max (level.peak, std::abs (s));
                    sum += static_cast<double> (s) * s;
                    ++count;
                }
        }
        level.rms = static_cast<float> (std::sqrt (sum / static_cast<double> (std::max (1L, count))));
        return level;
    }

    float db (float v) { return 20.0f * std::log10 (std::max (1.0e-9f, v)); }

    void setPresetDir (const juce::String& path)
    {
#if JUCE_WINDOWS
        _putenv_s ("GS2_PRESET_DIR", path.toRawUTF8());
#else
        if (path.isEmpty())
            unsetenv ("GS2_PRESET_DIR");
        else
            setenv ("GS2_PRESET_DIR", path.toRawUTF8(), 1);
#endif
    }
} // namespace

TEST_CASE ("factory presets only use known parameters, sources and ranges", "[presets]")
{
    const auto presets = factoryPresetData();
    REQUIRE (presets.size() >= 20);
    for (const auto& p : presets)
    {
        INFO ("preset " << p["name"].toString());
        REQUIRE (p.isObject());
        CHECK (p["name"].toString().isNotEmpty());
        CHECK (p["category"].toString().isNotEmpty());
        if (const auto* params = p["params"].getDynamicObject())
            for (const auto& prop : params->getProperties())
            {
                INFO ("parameter " << prop.name.toString());
                const auto id = gs2::paramFromKey (prop.name.toString().toStdString());
                REQUIRE (id != gs2::P::Count);
                const auto& s = gs2::spec (id);
                const auto v = static_cast<float> (prop.value);
                CHECK (v >= s.min);
                CHECK (v <= s.max);
            }
        if (const auto* mods = p["mods"].getArray())
        {
            CHECK (mods->size() <= gs2::kMaxRoutings);
            for (const auto& m : *mods)
            {
                INFO ("routing " << m["src"].toString() << " -> " << m["dst"].toString());
                CHECK (gs2::sourceFromKey (m["src"].toString().toStdString()) != gs2::Src::Count);
                const auto dst = gs2::paramFromKey (m["dst"].toString().toStdString());
                REQUIRE (dst != gs2::P::Count);
                CHECK (gs2::spec (dst).isModulatable());
            }
        }
    }
}

TEST_CASE ("every factory preset loads and makes a sensible sound", "[presets]")
{
    PluginProcessor plugin;
    const auto list = plugin.presets.list();
    int factoryCount = 0;
    for (const auto& info : list)
    {
        if (! info.factory)
            continue;
        ++factoryCount;
        INFO ("preset " << info.name);
        REQUIRE (plugin.presets.load (info.id));
        CHECK (plugin.presets.getCurrentName() == info.name);

        const bool low = info.category == "bass";
        const auto level = play (plugin, low ? std::initializer_list<int> { 36 } : std::initializer_list<int> { 60, 64, 67 }, 2.5);
        INFO ("peak " << db (level.peak) << " dB, rms " << db (level.rms) << " dB");
        CHECK (level.finite);
        CHECK (level.peak <= 1.0f);
        CHECK (db (level.rms) > -45.0f); // audible
        CHECK (db (level.rms) < -8.0f);  // not slammed into the limiter
        plugin.releaseResources();
    }
    CHECK (factoryCount >= 20);
}

TEST_CASE ("capture and apply round-trip a patch", "[presets]")
{
    PluginProcessor a;
    a.param (gs2::P::Cutoff)->setValueNotifyingHost (0.3f);
    a.param (gs2::P::UniVoices)->setValueNotifyingHost (gs2::spec (gs2::P::UniVoices).toNorm (5.0f));
    a.modulation.setDepth (gs2::Src::Macro2, gs2::P::Reso, -0.4f);
    a.modulation.setBypassed (gs2::Src::Macro2, gs2::P::Reso, true);
    a.modulation.setLfoShape (2, gs2::lfoshapes::sawDown());
    const auto preset = a.presets.capture ("round trip", "user");

    PluginProcessor b;
    REQUIRE (b.presets.apply (juce::JSON::parse (juce::JSON::toString (preset))));
    CHECK (std::abs (b.param (gs2::P::Cutoff)->getValue() - 0.3f) < 1.0e-4f);
    CHECK (std::lround (b.param (gs2::P::UniVoices)->convertFrom0to1 (b.param (gs2::P::UniVoices)->getValue())) == 5);
    const auto mods = b.modulation.routingsAsVar();
    REQUIRE (mods.size() == 1);
    CHECK (mods[0]["src"].toString() == "macro2");
    CHECK (std::abs (static_cast<float> (mods[0]["depth"]) + 0.4f) < 1.0e-4f);
    CHECK (static_cast<bool> (mods[0]["bypass"]));
    CHECK (b.modulation.getLfoShape (2).size() == gs2::lfoshapes::sawDown().size());

    // Loading init clears it all again
    b.presets.loadInit();
    CHECK (b.modulation.routingsAsVar().size() == 0);
    CHECK (std::abs (b.param (gs2::P::Cutoff)->getValue() - gs2::spec (gs2::P::Cutoff).toNorm (gs2::spec (gs2::P::Cutoff).def)) < 1.0e-4f);
}

TEST_CASE ("user presets save, list, load and delete", "[presets]")
{
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("gs2-preset-test-" + juce::String (juce::Random::getSystemRandom().nextInt()));
    setPresetDir (dir.getFullPathName());

    PluginProcessor plugin;
    plugin.param (gs2::P::Reso)->setValueNotifyingHost (0.7f);
    const auto id = plugin.presets.saveUser ("My: Sound/1");
    REQUIRE (id.isNotEmpty());
    CHECK (dir.getNumberOfChildFiles (juce::File::findFiles) == 1);

    const auto list = plugin.presets.list();
    const auto found = std::find_if (list.begin(), list.end(), [&] (const gs2::PresetInfo& p) { return p.id == id; });
    REQUIRE (found != list.end());
    CHECK (! found->factory);
    CHECK (found->category == "user");

    plugin.param (gs2::P::Reso)->setValueNotifyingHost (0.1f);
    REQUIRE (plugin.presets.load (id));
    CHECK (std::abs (plugin.param (gs2::P::Reso)->getValue() - 0.7f) < 1.0e-4f);

    // Ids can't escape the preset folder
    CHECK_FALSE (plugin.presets.load ("user/../../etc/passwd"));
    CHECK_FALSE (plugin.presets.remove ("factory/Init"));

    CHECK (plugin.presets.remove (id));
    CHECK (dir.getNumberOfChildFiles (juce::File::findFiles) == 0);
    dir.deleteRecursively();
    setPresetDir ({});
}

TEST_CASE ("the current preset name is saved with the plugin state", "[presets]")
{
    PluginProcessor a;
    const auto list = a.presets.list();
    REQUIRE (list.size() > 2);
    REQUIRE (a.presets.load (list[2].id));
    juce::MemoryBlock block;
    a.getStateInformation (block);

    PluginProcessor b;
    b.setStateInformation (block.getData(), static_cast<int> (block.getSize()));
    CHECK (b.presets.getCurrentName() == list[2].name);
    CHECK (b.presets.getCurrentId() == list[2].id);
}

// Hidden: prints each factory preset's level, for balancing them by ear and eye.
// Run with: ./build/Tests "[.levels]"
TEST_CASE ("factory preset levels", "[.levels]")
{
    PluginProcessor plugin;
    for (const auto& info : plugin.presets.list())
    {
        if (! info.factory)
            continue;
        plugin.presets.load (info.id);
        const bool low = info.category == "bass";
        const auto level = play (plugin, low ? std::initializer_list<int> { 36 } : std::initializer_list<int> { 60, 64, 67 }, 2.5);
        std::printf ("%-10s %-16s peak %6.1f dB  rms %6.1f dB\n", info.category.toRawUTF8(), info.name.toRawUTF8(), static_cast<double> (db (level.peak)), static_cast<double> (db (level.rms)));
        plugin.releaseResources();
    }
}
