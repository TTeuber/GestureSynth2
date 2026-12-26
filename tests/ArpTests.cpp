#include "EngineRig.h"
#include "engine/Arpeggiator.h"

#include <catch2/catch_test_macros.hpp>

using namespace gs2;
using namespace gs2::test;

namespace
{
    std::vector<int> run (Arpeggiator& arp, Arpeggiator::Mode mode, int octaves, int steps)
    {
        dsp::Random rng (3);
        std::vector<int> notes;
        Arpeggiator::Key out[Arpeggiator::kMaxStepNotes];
        for (int i = 0; i < steps; ++i)
        {
            const int n = arp.nextStep (mode, octaves, rng, out);
            notes.push_back (n > 0 ? out[0].note : -1);
        }
        return notes;
    }

    // Steps are observed through telemetry (published every ~400 samples, read every block)
    constexpr int kTolerance = 700;

    struct StepLog
    {
        std::vector<int> notes;
        std::vector<int> times; // sample index where each new step was first seen
    };

    // Renders block by block and logs every change of the arp's current note
    StepLog logSteps (Rig& rig, double seconds)
    {
        StepLog log;
        int last = -2;
        const int blocks = static_cast<int> (seconds * kRate / kBlock);
        for (int b = 0; b < blocks; ++b)
        {
            rig.run (static_cast<double> (kBlock) / kRate);
            const int note = rig.telemetry().arpNote;
            if (note != last && note >= 0)
            {
                log.notes.push_back (note);
                log.times.push_back (b * kBlock);
            }
            last = note;
        }
        return log;
    }
} // namespace

TEST_CASE ("arp patterns", "[arp]")
{
    Arpeggiator arp;
    arp.keyDown (64, 1, 1.0f, false);
    arp.keyDown (60, 1, 1.0f, false);
    arp.keyDown (67, 1, 1.0f, false);

    SECTION ("up over two octaves")
    {
        CHECK (run (arp, Arpeggiator::Mode::Up, 2, 7) == std::vector<int> { 60, 64, 67, 72, 76, 79, 60 });
    }
    SECTION ("down")
    {
        CHECK (run (arp, Arpeggiator::Mode::Down, 1, 4) == std::vector<int> { 67, 64, 60, 67 });
    }
    SECTION ("up-down doesn't repeat the ends")
    {
        CHECK (run (arp, Arpeggiator::Mode::UpDown, 1, 6) == std::vector<int> { 60, 64, 67, 64, 60, 64 });
    }
    SECTION ("down-up")
    {
        CHECK (run (arp, Arpeggiator::Mode::DownUp, 1, 5) == std::vector<int> { 67, 64, 60, 64, 67 });
    }
    SECTION ("as played")
    {
        CHECK (run (arp, Arpeggiator::Mode::Order, 1, 4) == std::vector<int> { 64, 60, 67, 64 });
    }
    SECTION ("chord plays everything, stepping octaves")
    {
        dsp::Random rng;
        Arpeggiator::Key out[Arpeggiator::kMaxStepNotes];
        CHECK (arp.nextStep (Arpeggiator::Mode::Chord, 2, rng, out) == 3);
        CHECK (out[0].note == 60);
        CHECK (arp.nextStep (Arpeggiator::Mode::Chord, 2, rng, out) == 3);
        CHECK (out[0].note == 72);
    }
    SECTION ("random never repeats a note twice in a row")
    {
        const auto notes = run (arp, Arpeggiator::Mode::Random, 1, 50);
        for (size_t i = 1; i < notes.size(); ++i)
            CHECK (notes[i] != notes[i - 1]);
    }
}

TEST_CASE ("arp latch keeps the chord until a new one is played", "[arp]")
{
    Arpeggiator arp;
    arp.keyDown (60, 1, 1.0f, true);
    arp.keyDown (63, 1, 1.0f, true);
    arp.keyUp (60, 1, true, false);
    arp.keyUp (63, 1, true, false);
    CHECK (arp.size() == 2);

    // A fresh gesture replaces the latched notes
    arp.keyDown (70, 1, 1.0f, true);
    CHECK (arp.size() == 1);

    // Turning latch off drops keys that are no longer held
    arp.keyUp (70, 1, true, false);
    arp.releaseHeld (false, false);
    CHECK_FALSE (arp.hasNotes());
}

TEST_CASE ("arp runs at the set rate in free time", "[arp][engine]")
{
    Rig rig;
    rig.set (P::ArpOn, 1.0f);
    rig.set (P::Tempo, 120.0f);
    rig.set (P::ArpRate, 3.0f); // 1/16 = 6000 samples at 120 bpm
    rig.run (0.01);
    rig.engine.noteOn (1, 60, 0.9f);
    rig.engine.noteOn (1, 64, 0.9f);
    const auto log = logSteps (rig, 1.0);

    REQUIRE (log.notes.size() >= 8);
    CHECK (log.notes[0] == 60);
    CHECK (log.notes[1] == 64);
    CHECK (log.notes[2] == 60);
    CHECK (std::abs ((log.times[7] - log.times[1]) - 6 * 6000) <= kTolerance);

    // Releasing every key stops it
    rig.engine.noteOff (1, 60, 0.0f);
    rig.engine.noteOff (1, 64, 0.0f);
    rig.run (0.6);
    CHECK (rig.telemetry().arpNote == -1);
    CHECK (rig.engine.getActiveVoiceCount() == 0);
}

TEST_CASE ("arp locks to the host grid", "[arp][engine]")
{
    Rig rig;
    rig.set (P::ArpOn, 1.0f);
    rig.set (P::ArpRate, 1.0f); // 1/8 = half a beat
    rig.transport = { 120.0, 0.1, true, true };
    rig.run (0.0);
    rig.engine.noteOn (1, 60, 0.9f);
    rig.engine.noteOn (1, 67, 0.9f);
    const auto log = logSteps (rig, 1.0);

    // First note right away, the next on the half-beat grid: (0.5 - 0.1) beats = 9600 samples
    REQUIRE (log.times.size() >= 3);
    CHECK (log.times[0] < kTolerance);
    CHECK (std::abs (log.times[1] - 9600) <= kTolerance);
    CHECK (std::abs ((log.times[2] - log.times[1]) - 12000) <= kTolerance);
}

TEST_CASE ("swing delays every second step", "[arp][engine]")
{
    Rig rig;
    rig.set (P::ArpOn, 1.0f);
    rig.set (P::Tempo, 120.0f);
    rig.set (P::ArpRate, 1.0f); // 1/8 = 12000 samples
    rig.set (P::ArpSwing, 0.75f); // 3:1 split of each pair
    rig.run (0.2);                // let the smoothed value settle
    rig.engine.noteOn (1, 60, 0.9f);
    rig.engine.noteOn (1, 64, 0.9f);
    const auto log = logSteps (rig, 1.5);
    REQUIRE (log.times.size() >= 4);
    const int a = log.times[1] - log.times[0];
    const int b = log.times[2] - log.times[1];
    CHECK (std::abs (a - 18000) <= kTolerance);
    CHECK (std::abs (b - 6000) <= kTolerance);
}

TEST_CASE ("turning the arp on takes over held keys", "[arp][engine]")
{
    Rig rig;
    rig.engine.noteOn (1, 60, 0.9f);
    rig.engine.noteOn (1, 64, 0.9f);
    rig.run (0.05);
    CHECK (rig.engine.getActiveVoiceCount() == 2);
    rig.set (P::ArpOn, 1.0f);
    const auto log = logSteps (rig, 0.5);
    REQUIRE (log.notes.size() >= 2);
    CHECK (log.notes[0] == 60);
    CHECK (log.notes[1] == 64);

    // Off again: the keys still down play as a chord
    rig.set (P::ArpOn, 0.0f);
    rig.run (0.05);
    CHECK (rig.telemetry().arpNote == -1);
    CHECK (rig.engine.getActiveVoiceCount() >= 2);
}
