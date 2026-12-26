#include "Helpers.h"
#include "core/Mailbox.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <set>

using namespace gs;
using namespace gs::test;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

TEST_CASE ("parameter table is consistent")
{
    std::set<std::string_view> ids, names;
    for (const auto& p : kParams)
    {
        INFO (p.id);
        CHECK (ids.insert (p.id).second);
        CHECK (names.insert (p.name).second);
        CHECK (p.max > p.min);
        CHECK (p.def >= p.min);
        CHECK (p.def <= p.max);
        CHECK ((p.kind != Kind::choice || p.choices.count == int (p.max) + 1));
        CHECK ((p.kind != Kind::log || p.min > 0.0f));
        CHECK (! (p.isDiscrete() && p.dest != Dest::none));
        for (float n : { 0.0f, 0.25f, 0.5f, 1.0f })
        {
            const float v = p.fromNorm (n);
            CHECK_THAT (p.fromNorm (p.toNorm (v)), WithinAbs (v, 1.0e-3f * (p.max - p.min)));
        }
        CHECK (findParam (p.id) == int (&p - kParams.data()));
    }
    CHECK (findParam ("nope") == -1);
}

TEST_CASE ("half-band filter passes the audio band and rejects images")
{
    const auto gainAt = [] (double f) // relative to the high sample rate
    {
        Halfband h;
        std::vector<float> out;
        for (int i = 0; i < 16384; ++i)
        {
            const auto s = [&] (int k) { return float (std::sin (2.0 * 3.141592653589793 * f * k)); };
            out.push_back (h.decimate (s (2 * i), s (2 * i + 1)));
        }
        return db (rms (out, 8192) * 1.41421356f);
    };
    CHECK_THAT (gainAt (0.01), WithinAbs (0.0f, 0.05f));
    CHECK_THAT (gainAt (18000.0 / 96000.0), WithinAbs (0.0f, 0.05f));
    CHECK (gainAt (28000.0 / 96000.0) < -90.0f);
    CHECK (gainAt (40000.0 / 96000.0) < -90.0f);
}

TEST_CASE ("oscillators stay clean at the top of the keyboard")
{
    // A 2 kHz-ish saw through the same path the voice uses. Any energy away from its
    // harmonics is aliasing.
    constexpr size_t n = 1 << 15;
    constexpr float sr = 48000.0f;
    const float f0 = 1431.0f * sr / float (n) * 1.0f; // exactly on a bin, not a divisor of the rate
    const auto worst = [&] (auto wave)
    {
        Halfband h;
        std::vector<float> out;
        const float dt = f0 / (sr * 2.0f);
        double phase = 0.1;
        const auto next = [&] { phase += double (dt); phase -= std::floor (phase); return wave (float (phase), dt); };
        for (size_t i = 0; i < n + 2048; ++i)
        {
            const float a = next(), b = next();
            if (const float v = h.decimate (a, b); i >= 2048)
                out.push_back (v);
        }
        const auto m = spectrum (out);
        float bad = 0.0f, good = 0.0f;
        for (size_t i = 8; i < m.size(); ++i)
        {
            const auto distance = std::min (i % 1431, 1431 - i % 1431);
            (distance <= 3 ? good : bad) = std::max (distance <= 3 ? good : bad, m[i]);
        }
        return db (bad / good);
    };
    CHECK (worst ([] (float p, float d) { return sawWave (p, d); }) < -70.0f);
    CHECK (worst ([] (float p, float d) { return pulseWave (p, d, 0.3f); }) < -70.0f);
}

TEST_CASE ("pulse has no offset at any width")
{
    for (float w : { 0.05f, 0.3f, 0.5f, 0.95f })
    {
        double sum = 0.0;
        const float dt = 1.0f / 200.0f;
        for (int i = 0; i < 200; ++i)
            sum += double (pulseWave (float (i) * dt, dt, w));
        CHECK_THAT (float (sum / 200.0), WithinAbs (0.0f, 0.011f));
    }
}

TEST_CASE ("ladder filter is in tune and stable")
{
    constexpr float sr = 96000.0f;
    SECTION ("cutoff sits near -3 dB per pole pair")
    {
        const auto response = [&] (float cutoff, float f, bool twoPole)
        {
            Ladder l;
            const auto c = LadderCoeffs::make (cutoff, 0.0f, 0.0f, sr);
            std::vector<float> out;
            for (int i = 0; i < 48000; ++i)
                out.push_back (l.process (0.01f * std::sin (kTwoPi * f * float (i) / sr), c.g, c.k, c.in, c.out, twoPole));
            return db (rms (out, 24000) * 141.421356f);
        };
        CHECK_THAT (response (1000.0f, 20.0f, false), WithinAbs (0.0f, 0.2f));
        CHECK_THAT (response (1000.0f, 1000.0f, false), WithinAbs (-12.0f, 0.3f));
        CHECK_THAT (response (1000.0f, 1000.0f, true), WithinAbs (-6.0f, 0.3f));
        CHECK_THAT (response (1000.0f, 8000.0f, false) - response (1000.0f, 4000.0f, false), WithinAbs (-23.0f, 1.5f));
        CHECK_THAT (response (1000.0f, 8000.0f, true) - response (1000.0f, 4000.0f, true), WithinAbs (-11.6f, 1.0f));
    }
    SECTION ("full resonance rings at the cutoff")
    {
        for (float cutoff : { 220.0f, 1000.0f, 6000.0f })
        {
            Ladder l;
            const auto c = LadderCoeffs::make (cutoff, 1.0f, 0.0f, sr);
            std::vector<float> out;
            for (int i = 0; i < 96000 + 32768; ++i)
                out.push_back (l.process (i == 0 ? 1.0f : 0.0f, c.g, c.k, c.in, c.out, false));
            const std::vector<float> tail (out.end() - 32768, out.end());
            CHECK (rms (tail) > 0.05f);
            CHECK (peak (tail) < 3.0f);
            CHECK_THAT (findPitch (tail, sr), WithinRel (cutoff, 0.02f));
        }
    }
    SECTION ("abuse does not blow it up")
    {
        Ladder l;
        Random random;
        float worst = 0.0f;
        for (int i = 0; i < 200000; ++i)
        {
            const auto c = LadderCoeffs::make (20.0f + 40000.0f * random.uni(), random.uni(), random.uni(), sr);
            worst = std::max (worst, std::abs (l.process (8.0f * random.bi(), c.g, c.k, c.in, c.out, i & 1)));
        }
        CHECK (std::isfinite (worst));
        CHECK (worst < 100.0f);
    }
}

TEST_CASE ("envelope timing and continuity")
{
    const float tick = 16.0f / 48000.0f;
    EnvSettings s { 0.1f, 0.2f, 0.5f, 0.3f, 0.3f, 0.6f, 0.6f };
    Envelope e;
    e.noteOn();
    float previous = 0.0f, biggest = 0.0f, t = 0.0f, peakAt = 0.0f, highest = 0.0f;
    const auto advance = [&] (float seconds)
    {
        for (float end = t + seconds; t < end; t += tick)
        {
            const float v = e.tick (s, tick);
            biggest = std::max (biggest, std::abs (v - previous));
            previous = v;
            if (v > highest) { highest = v; peakAt = t; }
        }
    };
    advance (0.6f);
    CHECK_THAT (peakAt, WithinAbs (0.1f, 0.002f));
    CHECK_THAT (highest, WithinAbs (1.0f, 0.02f));
    CHECK_THAT (previous, WithinAbs (0.5f, 0.001f));
    e.noteOff();
    advance (0.15f);
    e.noteOn(); // retrigger halfway through the release
    advance (0.5f);
    e.noteOff();
    advance (0.31f);
    CHECK_FALSE (e.active());
    CHECK (biggest < 0.04f);
}

TEST_CASE ("LFO shapes survive bad data")
{
    LfoShape s;
    s.count = 40;
    for (auto& p : s.points)
        p = { std::nanf (""), 9.0f, -40.0f };
    s.points[3].x = -2.0f;
    s.sanitise();
    CHECK (s.count == LfoShape::kMaxPoints);
    CHECK (s.points[0].x == 0.0f);
    CHECK (s.points[15].x == 1.0f);
    for (float p = 0.0f; p <= 1.0f; p += 0.01f)
    {
        CHECK (s.at (p) >= 0.0f);
        CHECK (s.at (p) <= 1.0f);
    }
    s.count = 1;
    s.sanitise();
    CHECK (s == LfoShape::sine());
}

TEST_CASE ("LFO modes")
{
    LfoTable table;
    table.render (LfoShape::sine());
    LfoSettings s;
    s.cyclesPerSecond = 2.0;
    const float tick = 16.0f / 48000.0f;

    SECTION ("the default shape is close to a sine")
    {
        for (float p = 0.0f; p < 1.0f; p += 0.01f)
            CHECK_THAT (table.at (p), WithinAbs (std::sin (kTwoPi * p), 0.05f));
    }
    SECTION ("sample and hold steps once per cycle, drift never steps")
    {
        Lfo hold, drift;
        hold.seed (7);
        drift.seed (7);
        s.mode = LfoMode::sampleHold;
        int changes = 0;
        float previous = hold.tick (s, table, tick), last = 0.0f, biggest = 0.0f;
        bool first = true;
        for (int i = 0; i < 30000; ++i) // 10 seconds
        {
            const float v = hold.tick (s, table, tick);
            changes += v != previous ? 1 : 0;
            previous = v;
            auto d = s;
            d.mode = LfoMode::drift;
            const float w = drift.tick (d, table, tick);
            if (! first)
                biggest = std::max (biggest, std::abs (w - last));
            last = w;
            first = false;
        }
        CHECK (changes >= 19);
        CHECK (changes <= 21);
        CHECK (biggest < 0.01f);
    }
    SECTION ("song mode depends only on position")
    {
        Lfo a, b;
        a.seed (3);
        b.seed (3);
        for (auto mode : { LfoMode::shape, LfoMode::sampleHold, LfoMode::drift })
        {
            s.mode = mode;
            s.trigger = LfoTrigger::song;
            s.songCycles = 1.0;
            a.tick (s, table, tick);
            s.songCycles = 12.37;
            CHECK (a.tick (s, table, tick) == b.tick (s, table, tick));
        }
    }
}

TEST_CASE ("mailbox delivers the latest complete value")
{
    Mailbox<int> m;
    CHECK_FALSE (m.collect());
    m.post (1);
    m.post (2);
    CHECK (m.collect());
    CHECK (m.read() == 2);
    CHECK_FALSE (m.collect());
    m.post (3);
    CHECK (m.collect());
    CHECK (m.read() == 3);
}

namespace
{
struct Recorder
{
    std::vector<int> on;
    int sounding = 0, most = 0;
    void noteOn (int n, int, float) { on.push_back (n); most = std::max (most, ++sounding); }
    void noteOff (int, int) { --sounding; }
};

std::vector<int> play (ArpMode mode, int octaves, int steps, std::vector<int> keys, float gate = 0.5f)
{
    Arp arp;
    Random random;
    Recorder out;
    ArpSettings s;
    s.mode = mode;
    s.octaves = octaves;
    s.gate = gate;
    s.levels.fill (1.0f);
    for (int k : keys)
        arp.keyDown (k, 0, 1.0f, false);
    for (double p = 0.0; p < double (steps); p += 0.05)
        arp.tick (p, s, random, out);
    arp.silence (out);
    CHECK (out.sounding == 0);
    return out.on;
}
} // namespace

TEST_CASE ("arpeggiator orders")
{
    using V = std::vector<int>;
    CHECK (play (ArpMode::up, 1, 4, { 67, 60, 64 }) == V { 60, 64, 67, 60 });
    CHECK (play (ArpMode::down, 1, 4, { 67, 60, 64 }) == V { 67, 64, 60, 67 });
    CHECK (play (ArpMode::upDown, 1, 6, { 67, 60, 64 }) == V { 60, 64, 67, 64, 60, 64 });
    CHECK (play (ArpMode::downUp, 1, 5, { 67, 60, 64 }) == V { 67, 64, 60, 64, 67 });
    CHECK (play (ArpMode::played, 1, 4, { 67, 60, 64 }) == V { 67, 60, 64, 67 });
    CHECK (play (ArpMode::up, 2, 5, { 60, 64 }) == V { 60, 64, 72, 76, 60 });
    CHECK (play (ArpMode::chord, 2, 2, { 60, 64 }) == V { 60, 64, 72, 76 });
    CHECK (play (ArpMode::upDown, 1, 3, { 60 }) == V { 60, 60, 60 });
    CHECK (play (ArpMode::random, 2, 50, { 60, 64 }).size() == 50);
}

TEST_CASE ("arpeggiator rests, hold and swing")
{
    Arp arp;
    Random random;
    Recorder out;
    ArpSettings s;
    s.levels.fill (1.0f);
    s.levels[1] = 0.0f;
    s.steps = 4;
    s.hold = true;
    arp.keyDown (60, 0, 1.0f, true);
    arp.keyDown (64, 0, 1.0f, true);
    arp.keyUp (60, true);
    arp.keyUp (64, true);
    for (double p = 0.0; p < 8.0; p += 0.05)
        arp.tick (p, s, random, out);
    CHECK (out.on == std::vector<int> { 60, 64, 60, 64, 60, 64 }); // step 2 of 4 rests
    arp.keyDown (72, 0, 1.0f, true); // a new chord replaces the held one
    out.on.clear();
    for (double p = 8.0; p < 10.0; p += 0.05)
        arp.tick (p, s, random, out);
    CHECK (out.on == std::vector<int> { 72 });
    arp.keyUp (72, true);
    arp.dropReleased();
    CHECK_FALSE (arp.hasKeys());

    Arp swung;
    s.levels.fill (1.0f);
    s.swing = 0.6f;
    swung.keyDown (60, 0, 1.0f, false);
    std::vector<double> starts;
    Recorder r;
    for (double p = 0.0; p < 3.99; p += 0.01)
    {
        const auto before = r.on.size();
        swung.tick (p, s, random, r);
        if (r.on.size() > before)
            starts.push_back (p);
    }
    REQUIRE (starts.size() == 4);
    CHECK_THAT (starts[1], WithinAbs (1.3, 0.02));
    CHECK_THAT (starts[2], WithinAbs (2.0, 0.02));
    CHECK_THAT (starts[3], WithinAbs (3.3, 0.02));
}
