#include "Helpers.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace gs;
using namespace gs::test;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace
{
constexpr size_t kWindow = 1 << 15;

// A plain saw with nothing in the way.
Rig open (double sr = 48000.0)
{
    Rig r (sr);
    r.set (P::lp_cut, 20000.0f).set (P::lp_res, 0.0f).set (P::env1_s, 1.0f);
    return r;
}
} // namespace

TEST_CASE ("notes are in tune at every sample rate")
{
    for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        auto r = open (sr);
        r.note (69);
        r.run (int (sr * 0.3) + int (kWindow));
        INFO (sr);
        CHECK_THAT (findPitch (r.last (kWindow), float (sr)), WithinRel (440.0f, 0.0005f));
    }
}

TEST_CASE ("silence in, silence out; and voices free themselves")
{
    auto r = open();
    r.run (4800);
    CHECK (peak (r.left) == 0.0f);
    r.note (60);
    r.run (4800);
    CHECK (r.engine->activeVoices() == 1);
    CHECK (rms (r.last (2400)) > 0.02f);
    r.off (60);
    r.run (24000);
    CHECK (r.engine->activeVoices() == 0);
    CHECK (peak (r.last (4800)) < 1.0e-5f);
}

TEST_CASE ("output does not depend on the host's block size")
{
    const auto render = [] (std::vector<int> blocks)
    {
        auto r = open();
        r.set (P::cho_mode, 1).set (P::dly_on, 1).set (P::rev_on, 1).set (P::arp_on, 1).set (P::lp_cut, 900.0f);
        r.set (P::uni_count, 3);
        r.route (0, Src::lfo1, P::lp_cut, 0.3f, true).route (1, Src::env2, P::osc_pw, 0.4f);
        r.engine->push ({ 5, Event::noteOn, 0, 60, 0.9f });
        r.engine->push ({ 300, Event::noteOn, 0, 67, 0.7f });
        size_t i = 0;
        while (r.left.size() < 30000)
        {
            const int n = blocks[i++ % blocks.size()];
            r.run (std::min (n, 30000 - int (r.left.size())), n);
        }
        return r.left;
    };
    const auto a = render ({ 512 });
    CHECK (rms (a) > 0.01f);
    CHECK (render ({ 64 }) == a);
    CHECK (render ({ 1, 7, 480, 33, 1024 }) == a);
}

TEST_CASE ("nothing clicks")
{
    // A low sine passed through everything: any sample-to-sample jump well beyond the
    // sine's own slope is a click.
    const auto quiet = []
    {
        auto r = open();
        r.set (P::osc_saw, 0.0f).set (P::osc_sub, 1.0f).set (P::osc_shape, 0.0f).set (P::env1_r, 0.001f).set (P::env1_a, 0.001f);
        return r;
    };
    const auto biggestStep = [] (const std::vector<float>& x)
    {
        float b = 0.0f;
        for (size_t i = 1; i < x.size(); ++i)
            b = std::max (b, std::abs (x[i] - x[i - 1]));
        return b;
    };

    SECTION ("steady tone, for reference")
    {
        auto r = quiet();
        r.note (48);
        r.run (9600);
        CHECK (biggestStep (r.last (4800)) < 0.01f);
    }
    SECTION ("short release")
    {
        auto r = quiet();
        r.note (48);
        r.run (9000);
        r.off (48);
        r.run (4800);
        CHECK (biggestStep (r.last (4800)) < 0.03f);
    }
    SECTION ("stealing a voice")
    {
        auto r = quiet();
        r.set (P::voice_count, 1).set (P::env1_a, 0.01f);
        r.note (48);
        r.run (9000);
        r.note (52);
        r.run (4800);
        CHECK (biggestStep (r.last (4800)) < 0.03f);
    }
    SECTION ("jumping parameters")
    {
        auto r = quiet();
        r.note (48);
        r.run (9000);
        r.set (P::amp_level, 0.2f).set (P::amp_pan, -1.0f).set (P::lp_cut, 200.0f);
        r.run (4800);
        r.set (P::amp_level, 0.8f).set (P::amp_pan, 1.0f).set (P::lp_cut, 9000.0f);
        r.run (4800);
        CHECK (biggestStep (r.last (9600)) < 0.03f);
    }
    SECTION ("effects switched on and off")
    {
        auto r = quiet();
        r.note (48);
        r.run (9000);
        for (float on : { 1.0f, 0.0f, 1.0f, 0.0f })
        {
            r.set (P::cho_mode, on).set (P::dly_on, on).set (P::rev_on, on);
            r.run (4800);
        }
        CHECK (biggestStep (r.last (19200)) < 0.03f);
    }
}

TEST_CASE ("ranges, tune, bend and modulation move the pitch as labelled")
{
    const auto pitchOf = [] (Rig& r)
    {
        r.run (9600 + int (kWindow));
        return findPitch (r.last (kWindow), 48000.0f);
    };

    SECTION ("range") { auto r = open(); r.set (P::osc_range, 0); r.note (69); CHECK_THAT (pitchOf (r), WithinRel (220.0f, 0.001f)); }
    SECTION ("tune") { auto r = open(); r.set (P::osc_tune, 12.0f); r.note (69); CHECK_THAT (pitchOf (r), WithinRel (880.0f, 0.001f)); }
    SECTION ("wheel bend")
    {
        auto r = open();
        r.note (69);
        r.send (Event::bend, 1.0f);
        CHECK_THAT (pitchOf (r), WithinRel (440.0f * semitones (2.0f), 0.001f));
    }
    SECTION ("squared depth: half depth is a quarter of the range")
    {
        auto r = open();
        r.set (P::macro1, 1.0f).route (0, Src::macro1, P::osc_tune, 0.5f);
        r.note (69);
        CHECK_THAT (pitchOf (r), WithinRel (440.0f * 2.0f, 0.001f)); // 0.25 * 48 semitones
    }
    SECTION ("glide")
    {
        auto r = open();
        r.set (P::glide, 0.2f);
        r.note (57);
        r.run (4800);
        r.off (57);
        r.note (69);
        r.run (240);
        CHECK (r.engine->activeVoices() == 2);
        CHECK_THAT (pitchOf (r), WithinRel (440.0f, 0.001f));
    }
}

TEST_CASE ("MPE bends one note at a time")
{
    auto r = open();
    r.set (P::mpe_on, 1).set (P::mpe_range, 48);
    r.note (57, 1.0f, 1);
    r.note (69, 1.0f, 2);
    r.send (Event::bend, 12.0f / 48.0f, 2);
    r.run (9600 + int (kWindow));
    const auto m = spectrum (r.last (kWindow));
    const auto level = [&] (float hz)
    {
        const auto b = size_t (hz * float (kWindow) / 48000.0f + 0.5f);
        return std::max ({ m[b - 1], m[b], m[b + 1] });
    };
    CHECK (level (220.0f) > 0.05f); // unbent
    CHECK (level (880.0f) > level (440.0f) * 0.9f); // bent an octave; 440 is only the first note's second harmonic
    CHECK (r.engine->activeVoices() == 2);

    SECTION ("pressure and slide are per note")
    {
        r.send (Event::pressure, 0.8f, 2);
        r.send (Event::slide, 0.3f, 2);
        r.run (4800);
        CHECK_THAT (r.engine->meters.sources[size_t (Src::pressure)].load(), WithinAbs (0.8f, 0.01f)); // newest voice
        CHECK_THAT (r.engine->meters.sources[size_t (Src::slide)].load(), WithinAbs (0.3f, 0.01f));
        r.send (Event::pressure, 0.1f, 1);
        r.run (4800);
        CHECK_THAT (r.engine->meters.sources[size_t (Src::pressure)].load(), WithinAbs (0.8f, 0.01f));
    }
}

TEST_CASE ("voice modes")
{
    SECTION ("poly respects the voice count")
    {
        auto r = open();
        r.set (P::voice_count, 4);
        for (int i = 0; i < 9; ++i)
        {
            r.note (48 + i * 3);
            r.run (480);
        }
        CHECK (r.engine->activeVoices() == 4);
    }
    SECTION ("legato keeps the envelope running, mono restarts it")
    {
        for (int mode : { 1, 2 })
        {
            auto r = open();
            r.set (P::voice_mode, float (mode)).set (P::env2_a, 1.0f);
            r.note (60);
            r.run (24000);
            r.note (64);
            r.run (480);
            const float env2 = r.engine->meters.sources[size_t (Src::env2)].load();
            const float progress = r.engine->meters.envProgress[1].load();
            INFO ("mode " << mode << " env " << env2);
            CHECK (r.engine->activeVoices() == 1);
            CHECK ((mode == 2 ? progress > 0.45f : progress < 0.1f));
        }
    }
    SECTION ("releasing a key returns to the one still held")
    {
        auto r = open();
        r.set (P::voice_mode, 1);
        r.note (57);
        r.run (4800);
        r.note (69);
        r.run (4800);
        r.off (69);
        r.run (9600 + int (kWindow));
        CHECK_THAT (findPitch (r.last (kWindow), 48000.0f), WithinRel (220.0f, 0.001f));
        r.off (57);
        r.run (24000);
        CHECK (r.engine->activeVoices() == 0);
    }
    SECTION ("sustain pedal")
    {
        auto r = open();
        r.send (Event::sustain, 1.0f);
        r.note (60);
        r.run (480);
        r.off (60);
        r.run (24000);
        CHECK (r.engine->activeVoices() == 1);
        r.send (Event::sustain, 0.0f);
        r.run (24000);
        CHECK (r.engine->activeVoices() == 0);
    }
    SECTION ("all notes off")
    {
        auto r = open();
        r.set (P::arp_on, 1).set (P::arp_hold, 1);
        r.note (60);
        r.note (64);
        r.run (9600);
        r.off (60);
        r.off (64);
        r.run (9600);
        CHECK (r.engine->activeVoices() > 0);
        r.send (Event::allOff, 0.0f);
        r.run (48000);
        CHECK (r.engine->activeVoices() == 0);
    }
}

TEST_CASE ("arpeggiator follows the song position")
{
    auto r = open();
    r.set (P::arp_on, 1).set (P::arp_div, 13); // sixteenths
    r.transport = { 120.0, 4.0, true };
    r.note (60);
    r.note (72);
    // At 120 bpm a sixteenth is 6000 samples; attacks should land there exactly.
    r.run (24000, 480);
    const auto loud = [&] (int at) { return rms (std::vector<float> (r.left.begin() + at, r.left.begin() + at + 1500)); };
    for (int step = 0; step < 4; ++step)
    {
        CHECK (loud (step * 6000 + 200) > 0.02f);
        CHECK (loud (step * 6000 + 200) > loud (step * 6000 + 4400) * 2.0f);
    }
}

TEST_CASE ("a note played at the moment the arp is switched is not lost")
{
    for (const float before : { 0.0f, 1.0f })
    {
        CAPTURE (before);
        auto r = open();
        r.set (P::arp_on, before);
        r.note (48);
        r.run (4800);
        r.off (48);
        r.set (P::arp_on, 1.0f - before);
        r.note (60);
        r.run (1200);
        CHECK (r.engine->activeVoices() > 0);
    }
}

TEST_CASE ("chords, unison and resonance stay within full scale")
{
    auto r = open();
    r.set (P::uni_count, 8).set (P::osc_pulse, 1.0f).set (P::osc_saw, 1.0f).set (P::osc_sub, 1.0f).set (P::osc_noise, 1.0f);
    r.set (P::amp_level, 1.0f).set (P::voice_count, 16).set (P::lp_res, 1.0f).set (P::lp_drive, 1.0f).set (P::lp_cut, 1500.0f);
    r.set (P::cho_mode, 3).set (P::dly_on, 1).set (P::dly_fbk, 1.0f).set (P::dly_mix, 1.0f).set (P::rev_on, 1).set (P::rev_mix, 1.0f).set (P::rev_decay, 30.0f);
    for (int i = 0; i < 16; ++i)
        r.note (30 + i * 5);
    r.run (48000 * 5);
    CHECK (std::isfinite (rms (r.left)));
    CHECK (peak (r.left) <= 1.0f);
    CHECK (peak (r.right) <= 1.0f);
}

TEST_CASE ("reverb tail lasts about as long as it says")
{
    for (float decay : { 1.0f, 4.0f })
    {
        Reverb reverb;
        reverb.prepare (48000.0f);
        Reverb::Settings s;
        s.on = true;
        s.decay = decay;
        s.mix = 1.0f;
        s.damp = 18000.0f;
        std::vector<float> l (size_t (48000.0f * (decay + 1.0f)), 0.0f), r = l;
        // let the send open, then an impulse
        for (size_t i = 9600; i < 9800; ++i)
            l[i] = r[i] = (i & 1) ? 0.5f : -0.4f;
        reverb.process (l.data(), r.data(), int (l.size()), s);
        const auto window = [&] (float t) { const auto a = size_t (9600 + t * 48000.0f); return db (rms (l, a, a + 4800)); };
        const float slope = (window (0.8f * decay) - window (0.2f * decay)) / (0.6f * decay);
        INFO ("decay " << decay << " slope " << slope << " dB/s");
        CHECK_THAT (-60.0f / slope, WithinRel (decay, 0.35f));
    }
}

TEST_CASE ("synced delay repeats on the beat")
{
    auto r = open();
    r.set (P::dly_on, 1).set (P::dly_sync, 1).set (P::dly_div, 10).set (P::dly_mix, 1.0f).set (P::dly_wow, 0.0f).set (P::env1_d, 0.01f).set (P::env1_s, 0.0f);
    r.transport = { 100.0, 0.0, false };
    r.run (4800);
    const auto start = r.left.size();
    r.note (72);
    r.run (48000);
    // An eighth at 100 bpm is 0.3 s.
    const auto at = [&] (float t) { const auto a = start + size_t (t * 48000.0f); return rms (r.left, a, a + 960); };
    CHECK (at (0.302f) > 0.005f);
    CHECK (at (0.302f) > at (0.27f) * 10.0f);
}

TEST_CASE ("modulating with a macro reaches effects")
{
    auto r = open();
    r.route (0, Src::macro1, P::rev_mix, 0.5f).set (P::rev_mix, 0.1f).set (P::macro1, 1.0f);
    r.run (4800);
    CHECK_THAT (r.engine->meters.values[size_t (idx (P::rev_mix))].load(), WithinAbs (0.6f, 0.001f));
}
