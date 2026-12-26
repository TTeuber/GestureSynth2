#include "Pump.h"

#include "plugin/Processor.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <new>

//==============================================================================
// Counts allocations made while a thread says it must not make any.
namespace
{
thread_local bool forbidden = false;
std::atomic<int> allocations { 0 };
struct NoAllocations
{
    NoAllocations() { forbidden = true; }
    ~NoAllocations() { forbidden = false; }
};
void* allocate (size_t size)
{
    if (forbidden)
        ++allocations;
    if (auto* p = std::malloc (size ? size : 1))
        return p;
    throw std::bad_alloc();
}
} // namespace

void* operator new (size_t n) { return allocate (n); }
void* operator new[] (size_t n) { return allocate (n); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete[] (void* p) noexcept { std::free (p); }
void operator delete (void* p, size_t) noexcept { std::free (p); }
void operator delete[] (void* p, size_t) noexcept { std::free (p); }

namespace
{
using gs::idx;
using gs::P;

struct Player
{
    explicit Player (gs::Processor& p, double rate = 48000.0, int block = 256, int channels = 2)
        : processor (p), buffer (channels, block), sampleRate (rate)
    {
        juce::AudioProcessor::BusesLayout layout;
        layout.outputBuses.add (channels == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
        REQUIRE (processor.setBusesLayout (layout));
        processor.setRateAndBufferSizeDetails (rate, block);
        processor.prepareToPlay (rate, block);
    }

    // Plays for a while and returns the loudest sample, failing on anything unsafe.
    float run (double seconds)
    {
        float peak = 0.0f;
        for (int done = 0; done < int (seconds * sampleRate); done += buffer.getNumSamples())
        {
            buffer.clear();
            processor.processBlock (buffer, midi);
            midi.clear();
            for (int c = 0; c < buffer.getNumChannels(); ++c)
                for (int i = 0; i < buffer.getNumSamples(); ++i)
                {
                    const float v = buffer.getSample (c, i);
                    if (! std::isfinite (v))
                        FAIL ("output is not finite");
                    peak = std::max (peak, std::abs (v));
                    sum += double (v) * double (v);
                    ++count;
                }
        }
        return peak;
    }
    void on (int note, float velocity = 0.8f) { midi.addEvent (juce::MidiMessage::noteOn (1, note, velocity), 0); }
    void off (int note) { midi.addEvent (juce::MidiMessage::noteOff (1, note), 0); }

    gs::Processor& processor;
    juce::AudioBuffer<float> buffer;
    juce::MidiBuffer midi;
    double sampleRate, sum = 0.0;
    int count = 0;
};

gs::Patch randomPatch (int seed)
{
    juce::Random random (seed);
    gs::Patch p;
    for (int i = 0; i < gs::kNumParams; ++i)
    {
        const auto& def = gs::kParams[size_t (i)];
        p.params[size_t (i)] = def.isDiscrete() ? def.toNorm (def.fromNorm (random.nextFloat())) : random.nextFloat();
    }
    for (auto& r : p.routes)
    {
        r = { random.nextInt (gs::kNumSources), random.nextInt (gs::kNumParams), random.nextFloat() * 2.0f - 1.0f, random.nextBool(), random.nextInt (5) == 0 };
        if (gs::kParams[size_t (r.dest)].dest == gs::Dest::none)
            r = {};
    }
    std::stable_partition (p.routes.begin(), p.routes.end(), [] (const auto& r) { return r.source >= 0; });
    for (auto& s : p.shapes)
    {
        s.count = 2 + random.nextInt (14);
        for (auto& point : s.points)
            point = { random.nextFloat(), random.nextFloat(), random.nextFloat() * 2.0f - 1.0f };
        std::sort (s.points.begin(), s.points.begin() + s.count, [] (const auto& a, const auto& b) { return a.x < b.x; });
        s.sanitise();
    }
    p.macroNames = { "one", "zwei", juce::String::fromUTF8 ("três"), "" };
    return p;
}

juce::MemoryBlock stateOf (gs::Processor& p)
{
    juce::MemoryBlock block;
    p.getStateInformation (block);
    return block;
}
} // namespace

//==============================================================================

TEST_CASE ("It plays when given a note and stops when told to")
{
    gs::Processor synth;
    Player player (synth);
    CHECK (player.run (0.2) == 0.0f);
    player.on (60);
    CHECK (player.run (0.5) > 0.05f);
    player.off (60);
    player.run (1.0);
    CHECK (player.run (0.2) < 1.0e-4f);
}

TEST_CASE ("Mono output and odd block sizes work")
{
    gs::Processor synth;
    Player player (synth, 44100.0, 77, 1);
    player.on (60);
    CHECK (player.run (0.3) > 0.05f);
}

TEST_CASE ("Every sample rate a host may ask for works")
{
    for (const double rate : { 22050.0, 44100.0, 88200.0, 96000.0, 192000.0 })
    {
        CAPTURE (rate);
        gs::Processor synth;
        synth.applyPatch (randomPatch (3));
        Player player (synth, rate, 512);
        player.on (48);
        player.on (60);
        CHECK (player.run (0.5) < 4.0f);
    }
}

TEST_CASE ("State survives a round trip")
{
    for (int seed = 1; seed <= 20; ++seed)
    {
        CAPTURE (seed);
        gs::Processor a, b;
        a.applyPatch (randomPatch (seed));
        const auto state = stateOf (a);
        b.setStateInformation (state.getData(), int (state.getSize()));
        CHECK (a.getPatch().soundsLike (b.getPatch()));
        const auto again = stateOf (b); // and does not drift
        a.setStateInformation (again.getData(), int (again.getSize()));
        CHECK (a.getPatch().soundsLike (randomPatch (seed)));
        CHECK_FALSE (b.canUndo());
    }
}

TEST_CASE ("Broken state is turned down and changes nothing")
{
    gs::Processor synth;
    synth.applyPatch (randomPatch (5));
    const auto before = stateOf (synth);
    const auto good = before.toString();
    for (const auto& bad : { juce::String(), juce::String ("not json"), juce::String ("{}"), juce::String ("[1,2,3]"), good.substring (0, good.length() / 2),
                             juce::String ("{\"format\":\"something-else\",\"params\":{\"lp_cut\":20}}") })
    {
        synth.setStateInformation (bad.toRawUTF8(), int (bad.getNumBytesAsUTF8()));
        CHECK ((stateOf (synth) == before));
    }
}

TEST_CASE ("State from another version keeps what it can")
{
    gs::Patch patch;
    const auto text = R"({"format":"gesture-synth-2","version":99,"name":"later","params":{"lp_cut":500,"from_the_future":3,"lp_res":"loud","voice_mode":"mono","osc_saw":1e99},
        "routes":[{"from":"lfo1","to":"lp_cut","depth":7},{"from":"nobody","to":"lp_cut","depth":1},{"from":"lfo1","to":"voice_mode","depth":1},"junk"],
        "shapes":{"lfo1":[[0,0],[2,"x"],[0.5,0.2]],"lfo2":"no"},"macros":[1,"two"]})";
    REQUIRE (gs::Patch::fromString (text, patch));
    const auto value = [&] (P p) { return gs::def (p).fromNorm (patch.params[size_t (idx (p))]); };
    CHECK (value (P::lp_cut) == Catch::Approx (500.0f));
    CHECK (value (P::lp_res) == Catch::Approx (0.1f));
    CHECK (value (P::voice_mode) == 1.0f);
    CHECK (value (P::osc_saw) >= 0.0f);
    CHECK (value (P::osc_saw) <= 1.0f);
    CHECK (patch.routes[0].depth == 1.0f);
    CHECK (patch.routes[1].source == -1);
    CHECK (patch.shapes[0].points[size_t (patch.shapes[0].count - 1)].x == 1.0f);
    CHECK (patch.shapes[1].count == 5);
}

TEST_CASE ("Undo and redo cover everything in a patch")
{
    gs::Processor synth;
    CHECK_FALSE (synth.canUndo());
    const auto first = synth.getPatch();

    synth.parameter (idx (P::lp_cut)).setValueNotifyingHost (0.3f);
    synth.commit();
    auto routes = synth.getPatch().routes;
    routes[1] = { int (gs::Src::lfo1), idx (P::lp_cut), 0.4f, true, false };
    synth.setRoutes (routes);
    synth.commit();
    synth.setMacroName (0, "Glow");
    synth.commit();
    const auto last = synth.getPatch();
    CHECK (synth.isEdited());

    CHECK (synth.undo());
    CHECK (synth.undo());
    CHECK (synth.undo());
    CHECK (synth.getPatch().soundsLike (first));
    CHECK_FALSE (synth.isEdited());
    CHECK_FALSE (synth.undo());
    CHECK (synth.redo());
    CHECK (synth.redo());
    CHECK (synth.redo());
    CHECK_FALSE (synth.redo());
    CHECK (synth.getPatch().soundsLike (last));

    synth.undo();
    synth.parameter (idx (P::lp_res)).setValueNotifyingHost (0.9f);
    synth.commit();
    CHECK_FALSE (synth.canRedo());
}

TEST_CASE ("Presets can be saved, found, loaded and thrown away")
{
    gs::Processor synth;
    synth.applyPatch (randomPatch (9));
    const auto id = synth.savePreset ("  My: Sound / 1 ", "pads");
    REQUIRE (id.isNotEmpty());
    CHECK (synth.presetId() == id);
    CHECK_FALSE (synth.isEdited());

    gs::Processor other; // another instance sees it
    REQUIRE (other.loadPreset (id));
    CHECK (other.getPatch().soundsLike (synth.getPatch()));
    CHECK (other.getPatch().name == "my: sound / 1");

    CHECK (synth.savePreset ("   ", "pads").isEmpty());
    CHECK_FALSE (synth.presets.remove ("factory/init"));
    CHECK_FALSE (synth.loadPreset ("user/../../../etc/passwd"));
    CHECK (synth.presets.remove (id));
    CHECK_FALSE (synth.loadPreset (id));
}

TEST_CASE ("Hosts can read and type parameter values")
{
    gs::Processor synth;
    for (int i = 0; i < gs::kNumParams; ++i)
    {
        auto& p = synth.parameter (i);
        CAPTURE (p.info.id);
        CHECK (p.getDefaultValue() == Catch::Approx (p.getValue()).margin (1.0e-5));
        for (const float v : { 0.0f, 0.2f, 0.5f, 0.77f, 1.0f })
        {
            const float snapped = p.info.toNorm (p.info.fromNorm (v));
            const auto text = p.getText (snapped, 0);
            CAPTURE (text);
            CHECK (p.getText (p.getValueForText (text), 0) == text);
        }
    }
}

TEST_CASE ("MPE controllers can set the synth up")
{
    gs::Processor synth;
    Player player (synth);
    const auto cc = [&] (int channel, int number, int value) { player.midi.addEvent (juce::MidiMessage::controllerEvent (channel, number, value), 0); };
    for (const auto [channel, lsb, value] : { std::array { 1, 6, 15 }, std::array { 2, 0, 24 }, std::array { 1, 0, 7 } })
    {
        cc (channel, 101, 0);
        cc (channel, 100, lsb);
        cc (channel, 6, value);
    }
    player.run (0.05);
    const auto value = [&] (P p) { return gs::def (p).fromNorm (synth.parameter (idx (p)).getValue()); };
    CHECK (pumpUntil (1000, [&] { return value (P::mpe_on) == 1.0f && value (P::mpe_range) == 24.0f && value (P::bend_range) == 7.0f; }));
}

TEST_CASE ("The audio thread never allocates")
{
    gs::Processor synth;
    synth.applyPatch (randomPatch (2));
    synth.parameter (idx (P::arp_on)).setValueNotifyingHost (1.0f);
    synth.parameter (idx (P::rev_on)).setValueNotifyingHost (1.0f);
    synth.parameter (idx (P::dly_on)).setValueNotifyingHost (1.0f);
    synth.setRateAndBufferSizeDetails (48000.0, 512);
    synth.prepareToPlay (48000.0, 512);

    juce::AudioBuffer<float> buffer (2, 512);
    juce::MidiBuffer midi;
    midi.ensureSize (4096);
    juce::Random random (1);
    allocations = 0;
    for (int block = 0; block < 400; ++block)
    {
        midi.clear();
        for (int i = 0; i < 6; ++i)
        {
            const int note = 40 + random.nextInt (40), at = random.nextInt (512), channel = 1 + random.nextInt (3);
            if (random.nextBool())
                midi.addEvent (juce::MidiMessage::noteOn (channel, note, random.nextFloat()), at);
            else
                midi.addEvent (juce::MidiMessage::noteOff (channel, note), at);
        }
        midi.addEvent (juce::MidiMessage::pitchWheel (1, random.nextInt (16384)), 3);
        midi.addEvent (juce::MidiMessage::controllerEvent (1, 74, random.nextInt (128)), 9);
        if (block % 50 == 0)
            synth.setRoutes (randomPatch (block).routes);
        const NoAllocations guard;
        synth.processBlock (buffer, midi);
    }
    CHECK (allocations.load() == 0);
}

TEST_CASE ("Saving and restoring from another thread while playing is safe")
{
    gs::Processor synth;
    const auto one = [] { gs::Processor p; p.applyPatch (randomPatch (11)); return stateOf (p); }();
    const auto two = [] { gs::Processor p; p.applyPatch (randomPatch (12)); return stateOf (p); }();
    std::atomic<bool> stop { false };
    std::thread host ([&]
    {
        for (int i = 0; i < 60; ++i)
        {
            const auto& s = i % 2 ? one : two;
            synth.setStateInformation (s.getData(), int (s.getSize()));
            stateOf (synth);
        }
        stop = true;
    });
    Player player (synth);
    player.on (50);
    while (! stop)
    {
        CHECK (player.run (0.02) < 8.0f);
        synth.isEdited();
        synth.canUndo();
        synth.presetId();
    }
    host.join();
}

//==============================================================================

TEST_CASE ("Every factory preset is sound", "[presets]")
{
    gs::Processor synth;
    juce::StringArray names;
    const juce::StringArray categories { "bass", "leads", "keys", "plucks", "pads", "arps", "gestures", "fx", "templates" };
    REQUIRE (synth.presets.list().size() > 0);

    for (const auto& entry : synth.presets.list())
    {
        CAPTURE (entry.id.toStdString());
        CHECK_FALSE (names.contains (entry.name));
        names.add (entry.name);
        CHECK (entry.name == entry.name.toLowerCase());
        CHECK (entry.name.length() <= 16);
        CHECK (categories.contains (entry.category));

        // Nothing in the file may be misspelt, since loading skips what it does not know.
        juce::var json;
        const auto file = juce::File (GS_SOURCE_DIR).getChildFile ("presets").getChildFile (entry.id.fromFirstOccurrenceOf ("/", false, false) + ".json");
        REQUIRE (juce::JSON::parse (file.loadFileAsString(), json).wasOk());
        gs::Patch patch;
        REQUIRE (gs::Patch::fromJson (json, patch));
        for (const auto& p : json["params"].getDynamicObject()->getProperties())
        {
            CAPTURE (p.name.toString().toStdString());
            const int i = gs::findParam (p.name.toString().toStdString());
            REQUIRE (i >= 0);
            const auto& info = gs::kParams[size_t (i)];
            if (info.kind == gs::Kind::choice)
                CHECK (gs::formatValue (info, info.fromNorm (patch.params[size_t (i)])) == p.value.toString());
            else
                CHECK (double (info.fromNorm (patch.params[size_t (i)])) == Catch::Approx (double (p.value)).epsilon (1.0e-3).margin (1.0e-4));
        }
        if (const auto* routes = json["routes"].getArray())
            CHECK (routes->size() == std::count_if (patch.routes.begin(), patch.routes.end(), [] (const auto& r) { return r.source >= 0; }));

        // Loud enough to notice, quiet enough not to clip, and silent again in the end.
        REQUIRE (synth.loadPreset (entry.id));
        CHECK_FALSE (synth.isEdited());
        Player player (synth);
        for (const int note : { 48, 55, 60, 64 })
            player.on (note, 0.8f);
        const float peak = player.run (3.0);
        CHECK (peak > 0.08f);
        CHECK (peak < 1.0f);
        for (const int note : { 48, 55, 60, 64 })
            player.off (note);
        player.run (25.0);
        CHECK (player.run (1.0) < 0.01f);
    }
}
