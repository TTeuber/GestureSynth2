// Engine tests: run the JUCE-free engine directly, with parameters held in plain atomics.

#include "dsp/Envelope.h"
#include "dsp/Filters.h"
#include "engine/Engine.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <chrono>
#include <cmath>
#include <vector>

using namespace gs2;

namespace
{
    constexpr double kRate = 48000.0;
    constexpr int kBlock = 256;

    struct Rig
    {
        std::array<std::atomic<float>, kNumParams> values {};
        Engine engine;
        std::vector<float> left, right;

        Rig()
        {
            ParamSources sources {};
            for (int p = 0; p < kNumParams; ++p)
            {
                values[static_cast<size_t> (p)].store (paramSpecs()[static_cast<size_t> (p)].def);
                sources[static_cast<size_t> (p)] = &values[static_cast<size_t> (p)];
            }
            engine.setParameterSources (sources);
            engine.prepare (kRate, kBlock);
            set (P::Drift, 0.0f);
        }

        void set (P p, float plain) { values[static_cast<size_t> (idx (p))].store (plain); }

        // Renders `seconds` of audio, appending to left/right
        void run (double seconds)
        {
            const int total = static_cast<int> (seconds * kRate);
            std::vector<float> l (kBlock), r (kBlock);
            for (int done = 0; done < total; done += kBlock)
            {
                const int n = std::min (kBlock, total - done);
                engine.beginBlock ({}, n);
                engine.render (l.data(), r.data(), n);
                engine.endBlock();
                left.insert (left.end(), l.begin(), l.begin() + n);
                right.insert (right.end(), r.begin(), r.begin() + n);
            }
        }

        void clear()
        {
            left.clear();
            right.clear();
        }

        const Telemetry& telemetry()
        {
            engine.telemetryOutput().fetch();
            return engine.telemetryOutput().readBuffer();
        }

        void route (Src s, P dest, float depth, bool bipolar = true)
        {
            auto& t = engine.routingInput().writeBuffer();
            t.routings[static_cast<size_t> (t.count)] = { s, dest, depth, bipolar, false };
            t.count++;
            t.rebuildIndex();
            engine.routingInput().publish();
            // Keep the next write buffer in step so further routes accumulate
            engine.routingInput().writeBuffer() = t;
        }
    };

    float rms (const std::vector<float>& x, size_t from = 0, size_t to = SIZE_MAX)
    {
        to = std::min (to, x.size());
        double sum = 0.0;
        for (size_t i = from; i < to; ++i)
            sum += static_cast<double> (x[i]) * static_cast<double> (x[i]);
        return to > from ? static_cast<float> (std::sqrt (sum / static_cast<double> (to - from))) : 0.0f;
    }

    // Fundamental estimate from rising zero crossings
    float estimateHz (const std::vector<float>& x, size_t from, size_t to)
    {
        int first = -1, last = -1, count = 0;
        for (size_t i = from + 1; i < to; ++i)
            if (x[i - 1] < 0.0f && x[i] >= 0.0f)
            {
                if (first < 0)
                    first = static_cast<int> (i);
                last = static_cast<int> (i);
                ++count;
            }
        if (count < 2)
            return 0.0f;
        return static_cast<float> (count - 1) * static_cast<float> (kRate) / static_cast<float> (last - first);
    }

    bool allFinite (const std::vector<float>& x)
    {
        for (float v : x)
            if (! std::isfinite (v))
                return false;
        return true;
    }
} // namespace

TEST_CASE ("envelope stages", "[dsp]")
{
    dsp::Envelope env;
    env.prepare (48000.0f);
    dsp::Envelope::Params p;
    p.attack = 0.01f;
    p.decay = 0.1f;
    p.sustain = 0.5f;
    p.release = 0.2f;

    env.trigger();
    env.advance (p, 240); // half the attack
    CHECK (env.getStage() == dsp::Envelope::Stage::Attack);
    CHECK (env.getValue() > 0.2f);
    env.advance (p, 240 + 4800 + 10);
    CHECK (env.getStage() == dsp::Envelope::Stage::Sustain);
    CHECK_THAT (env.getValue(), Catch::Matchers::WithinAbs (0.5, 1e-5));

    env.release();
    env.advance (p, 4800);
    CHECK (env.getStage() == dsp::Envelope::Stage::Release);
    CHECK (env.getValue() < 0.5f);
    env.advance (p, 4801);
    CHECK_FALSE (env.isActive());
    CHECK (env.getValue() == 0.0f);

    // Retrigger starts from the current level
    env.trigger();
    env.advance (p, 4800 * 2);
    env.release();
    env.advance (p, 960);
    const float level = env.getValue();
    env.trigger();
    env.advance (p, 1);
    CHECK (env.getValue() >= level - 1e-4f);
}

TEST_CASE ("ladder stays bounded at full resonance", "[dsp]")
{
    dsp::Ladder ladder;
    dsp::Random rng (7);
    float peak = 0.0f;
    for (int i = 0; i < 48000; ++i)
    {
        const float cutoff = 50.0f * std::pow (400.0f, 0.5f + 0.5f * std::sin (static_cast<float> (i) * 0.0005f));
        const float y = ladder.process (rng.nextBipolar() * 4.0f, dsp::prewarp (cutoff, 48000.0f), dsp::ladderFeedback (1.0f));
        REQUIRE (std::isfinite (y));
        peak = std::max (peak, std::abs (y));
    }
    CHECK (peak < 4.0f);
}

TEST_CASE ("silence without notes", "[engine]")
{
    Rig rig;
    rig.run (0.5);
    CHECK (rms (rig.left) == 0.0f);
    CHECK (rig.engine.getActiveVoiceCount() == 0);
}

TEST_CASE ("a note plays at the right pitch and level", "[engine]")
{
    Rig rig;
    rig.set (P::Cutoff, 1500.0f);
    rig.engine.noteOn (1, 69, 1.0f);
    rig.run (1.0);
    const float hz = estimateHz (rig.left, 4800, rig.left.size());
    CHECK_THAT (hz, Catch::Matchers::WithinRel (440.0, 0.01));

    const float level = rms (rig.left, 24000);
    INFO ("single voice rms " << level);
    CHECK (level > 0.03f);
    CHECK (level < 0.4f);
    CHECK (allFinite (rig.left));

    // Octave switch: 16' is an octave down
    rig.clear();
    rig.set (P::OscRange, 1.0f);
    rig.run (0.5);
    CHECK_THAT (estimateHz (rig.left, 4800, rig.left.size()), Catch::Matchers::WithinRel (220.0, 0.01));
}

TEST_CASE ("note off releases to silence", "[engine]")
{
    Rig rig;
    rig.set (envParam (0, EnvField::Release), 0.1f);
    rig.engine.noteOn (1, 60, 0.8f);
    rig.run (0.3);
    CHECK (rig.engine.getActiveVoiceCount() == 1);
    rig.engine.noteOff (1, 60, 0.0f);
    rig.clear();
    rig.run (0.5);
    CHECK (rig.engine.getActiveVoiceCount() == 0);
    CHECK (rms (rig.left, rig.left.size() - 4800) == 0.0f);
}

TEST_CASE ("sustain pedal holds notes", "[engine]")
{
    Rig rig;
    rig.set (envParam (0, EnvField::Release), 0.05f);
    rig.engine.controller (1, 64, 1.0f);
    rig.engine.noteOn (1, 60, 0.8f);
    rig.run (0.1);
    rig.engine.noteOff (1, 60, 0.0f);
    rig.run (0.3);
    CHECK (rig.engine.getActiveVoiceCount() == 1);
    rig.engine.controller (1, 64, 0.0f);
    rig.run (0.3);
    CHECK (rig.engine.getActiveVoiceCount() == 0);
}

TEST_CASE ("polyphony limit and stealing", "[engine]")
{
    Rig rig;
    rig.set (P::Polyphony, 4.0f);
    rig.set (P::Cutoff, 300.0f); // smooth output, so jumps would show up
    rig.run (0.01);
    for (int n = 0; n < 4; ++n)
        rig.engine.noteOn (1, 48 + n * 3, 0.8f);
    rig.run (0.2);
    CHECK (rig.engine.getActiveVoiceCount() == 4);

    // Steal while everything is sounding: the output must stay continuous
    const size_t before = rig.left.size();
    rig.engine.noteOn (1, 72, 0.8f);
    rig.engine.noteOn (1, 75, 0.8f);
    rig.run (0.2);
    CHECK (rig.engine.getActiveVoiceCount() == 4);
    float maxJump = 0.0f;
    for (size_t i = before; i < rig.left.size(); ++i)
        maxJump = std::max (maxJump, std::abs (rig.left[i] - rig.left[i - 1]));
    INFO ("max sample jump " << maxJump);
    CHECK (maxJump < 0.05f);
}

TEST_CASE ("legato mode glides without retriggering", "[engine]")
{
    Rig rig;
    rig.set (P::VoiceMode, 2.0f);
    rig.run (0.01);
    rig.engine.noteOn (1, 60, 0.8f);
    rig.run (0.5);
    rig.engine.noteOn (1, 67, 0.8f);
    rig.run (0.05);
    auto& t = rig.telemetry();
    CHECK (t.activeVoices == 1);
    CHECK (t.voices[0].note == 67);
    CHECK (t.voices[0].env[0][0] != 1.0f); // not back in the attack stage

    // Releasing the top key falls back to the held one
    rig.engine.noteOff (1, 67, 0.0f);
    rig.run (0.05);
    CHECK (rig.telemetry().voices[0].note == 60);
}

TEST_CASE ("modulation moves the live value", "[engine]")
{
    Rig rig;
    rig.route (Src::Lfo1, P::Cutoff, 0.3f);
    rig.engine.noteOn (1, 60, 0.8f);
    float lo = 1.0f, hi = 0.0f;
    for (int i = 0; i < 60; ++i)
    {
        rig.run (0.02);
        const float v = rig.telemetry().liveNorm[static_cast<size_t> (idx (P::Cutoff))];
        lo = std::min (lo, v);
        hi = std::max (hi, v);
    }
    CHECK (hi - lo > 0.3f);
    const float base = spec (P::Cutoff).toNorm (spec (P::Cutoff).def);
    CHECK (lo < base);
    CHECK (hi > base);
}

TEST_CASE ("MPE bends one note only", "[engine]")
{
    Rig rig;
    rig.set (P::MpeOn, 1.0f);
    rig.run (0.01);
    rig.engine.noteOn (2, 60, 0.8f);
    rig.engine.noteOn (3, 64, 0.8f);
    rig.engine.pitchBend (2, 12.0f / 48.0f); // +12 semitones at the default 48 st range
    rig.run (0.05);
    auto& t = rig.telemetry();
    float hz60 = 0.0f, hz64 = 0.0f;
    for (const auto& v : t.voices)
    {
        if (v.active && v.note == 60)
            hz60 = v.pitchHz;
        if (v.active && v.note == 64)
            hz64 = v.pitchHz;
    }
    CHECK_THAT (hz60, Catch::Matchers::WithinRel (dsp::midiToHz (72.0f), 0.005f));
    CHECK_THAT (hz64, Catch::Matchers::WithinRel (dsp::midiToHz (64.0f), 0.005f));
}

TEST_CASE ("random parameters never produce NaN or overs", "[engine]")
{
    Rig rig;
    dsp::Random rng (1234);
    rig.route (Src::Lfo2, P::Cutoff, 0.5f);
    rig.route (Src::Env2, P::Reso, 0.8f);
    rig.route (Src::Lfo3, P::OscPw, -0.6f);
    for (int round = 0; round < 30; ++round)
    {
        for (int p = 0; p < kNumParams; ++p)
        {
            const auto& s = paramSpecs()[static_cast<size_t> (p)];
            if (P (p) == P::Master)
                continue;
            rig.set (P (p), s.snap (s.toPlain (rng.next01())));
        }
        for (int n = 0; n < 6; ++n)
            rig.engine.noteOn (1 + n, 30 + static_cast<int> (rng.next01() * 70.0f), rng.next01());
        rig.engine.pitchBend (1, rng.nextBipolar());
        rig.run (0.1);
        if (round % 3 == 0)
            rig.engine.allNotesOff();
    }
    REQUIRE (allFinite (rig.left));
    REQUIRE (allFinite (rig.right));
    float peak = 0.0f;
    for (float v : rig.left)
        peak = std::max (peak, std::abs (v));
    CHECK (peak <= 1.0f);
}

TEST_CASE ("16 voices of 8-voice unison run well faster than real time", "[engine][performance]")
{
    Rig rig;
    rig.set (P::Polyphony, 16.0f);
    rig.set (P::UniVoices, 8.0f);
    rig.set (P::SubLevel, 0.5f);
    rig.set (P::NoiseLevel, 0.2f);
    rig.route (Src::Lfo1, P::Cutoff, 0.2f);
    rig.route (Src::Env2, P::Cutoff, 0.4f);
    for (int n = 0; n < 16; ++n)
        rig.engine.noteOn (1, 40 + n * 2, 0.8f);

    const auto t0 = std::chrono::steady_clock::now();
    rig.run (5.0);
    const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    const double realtimeFactor = 5.0 / seconds;
    WARN ("worst-case patch renders at " << realtimeFactor << "x real time");
    CHECK (realtimeFactor > 4.0);
}
