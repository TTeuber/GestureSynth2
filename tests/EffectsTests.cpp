#include "dsp/Chorus.h"
#include "dsp/Reverb.h"
#include "dsp/TapeDelay.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <vector>

using namespace gs2::dsp;

namespace
{
    constexpr float kSr = 48000.0f;
    constexpr int kChunk = 32;

    // Runs an effect over a stereo signal in control-sized chunks
    template <typename Fx, typename Settings>
    void runFx (Fx& fx, const Settings& s, std::vector<float>& l, std::vector<float>& r)
    {
        for (size_t pos = 0; pos < l.size(); pos += kChunk)
        {
            const int n = static_cast<int> (std::min<size_t> (kChunk, l.size() - pos));
            fx.set (s, n);
            fx.process (l.data() + pos, r.data() + pos, n);
        }
    }

    float energy (const std::vector<float>& x, size_t from, size_t to)
    {
        double e = 0.0;
        for (size_t i = from; i < std::min (to, x.size()); ++i)
            e += static_cast<double> (x[i]) * static_cast<double> (x[i]);
        return static_cast<float> (e);
    }
} // namespace

TEST_CASE ("delay echoes at the set time", "[fx]")
{
    TapeDelay delay;
    delay.prepare (kSr);
    TapeDelay::Settings s;
    s.on = true;
    s.seconds = 0.1f;
    s.feedback = 0.0f;
    s.mix = 1.0f;
    s.wow = 0.0f;
    s.drive = 0.0f;
    s.pingPong = false;
    s.toneHz = 20000.0f;
    s.lowCutHz = 20.0f;

    // Let the switch-on fade finish before the impulse
    std::vector<float> l (48000, 0.0f), r (48000, 0.0f);
    l[4800] = r[4800] = 1.0f;
    runFx (delay, s, l, r);

    size_t peakAt = 0;
    float peak = 0.0f;
    for (size_t i = 4900; i < l.size(); ++i)
        if (std::abs (l[i]) > peak)
        {
            peak = std::abs (l[i]);
            peakAt = i;
        }
    CHECK (std::abs (static_cast<int> (peakAt) - (4800 + 4800)) <= 2);
    CHECK (peak > 0.5f);
}

TEST_CASE ("ping-pong alternates sides", "[fx]")
{
    TapeDelay delay;
    delay.prepare (kSr);
    TapeDelay::Settings s;
    s.on = true;
    s.seconds = 0.05f;
    s.feedback = 0.7f;
    s.mix = 1.0f;
    s.wow = 0.0f;
    s.pingPong = true;
    std::vector<float> l (24000, 0.0f), r (24000, 0.0f);
    l[2400] = r[2400] = 1.0f;
    runFx (delay, s, l, r);
    // First repeat (50 ms later) on the left only, second (100 ms) on the right
    CHECK (energy (l, 4700, 5100) > 10.0f * energy (r, 4700, 5100));
    CHECK (energy (r, 7100, 7500) > 10.0f * energy (l, 7100, 7500));
}

TEST_CASE ("full feedback with drive stays bounded", "[fx]")
{
    TapeDelay delay;
    delay.prepare (kSr);
    TapeDelay::Settings s;
    s.on = true;
    s.seconds = 0.02f;
    s.feedback = 1.0f;
    s.drive = 1.0f;
    s.mix = 1.0f;
    s.wow = 1.0f;
    std::vector<float> l (static_cast<size_t> (kSr * 5), 0.0f), r = l;
    Random rng (9);
    for (size_t i = 0; i < 4800; ++i)
        l[i] = r[i] = rng.nextBipolar();
    runFx (delay, s, l, r);
    float peak = 0.0f;
    for (float v : l)
    {
        REQUIRE (std::isfinite (v));
        peak = std::max (peak, std::abs (v));
    }
    CHECK (peak < 4.0f);
}

TEST_CASE ("reverb tail follows the decay time", "[fx]")
{
    Reverb reverb;
    reverb.prepare (kSr);
    Reverb::Settings s;
    s.on = true;
    s.decay = 2.0f;
    s.mix = 1.0f;
    s.preDelayMs = 0.0f;
    s.dampHz = 20000.0f;
    s.lowCutHz = 20.0f;
    s.mod = 0.0f;

    std::vector<float> l (static_cast<size_t> (kSr * 3), 0.0f), r = l;
    Random rng (5);
    for (size_t i = 4800; i < 4800 + 480; ++i)
        l[i] = r[i] = rng.nextBipolar();
    runFx (reverb, s, l, r);

    // RT60 = 2 s: 30 dB down per second
    const float early = energy (l, 24000, 24000 + 4800);
    const float late = energy (l, 72000, 72000 + 4800);
    const float dropDb = 10.0f * std::log10 (early / late);
    INFO ("energy drop over 1 s: " << dropDb << " dB");
    CHECK (dropDb > 22.0f);
    CHECK (dropDb < 38.0f);

    // Stereo: left and right tails differ
    float diff = 0.0f;
    for (size_t i = 24000; i < 28800; ++i)
        diff += std::abs (l[i] - r[i]);
    CHECK (diff > 1.0f);
}

TEST_CASE ("longest, biggest reverb stays stable", "[fx]")
{
    Reverb reverb;
    reverb.prepare (kSr);
    Reverb::Settings s;
    s.on = true;
    s.decay = 30.0f;
    s.size = 1.0f;
    s.mod = 1.0f;
    s.mix = 1.0f;
    s.dampHz = 20000.0f;
    std::vector<float> l (static_cast<size_t> (kSr * 8), 0.0f), r = l;
    Random rng (11);
    for (size_t i = 0; i < l.size(); ++i)
        l[i] = r[i] = rng.nextBipolar() * 0.3f;
    runFx (reverb, s, l, r);
    float peak = 0.0f;
    for (float v : l)
    {
        REQUIRE (std::isfinite (v));
        peak = std::max (peak, std::abs (v));
    }
    INFO ("peak " << peak);
    CHECK (peak < 20.0f);
}

TEST_CASE ("chorus widens a mono signal", "[fx]")
{
    Chorus chorus;
    chorus.prepare (kSr);
    Chorus::Settings s;
    s.on = true;
    s.mix = 1.0f;
    s.depth = 1.0f;
    std::vector<float> l (48000), r (48000);
    for (size_t i = 0; i < l.size(); ++i)
        l[i] = r[i] = std::sin (static_cast<float> (i) * 0.05f);
    runFx (chorus, s, l, r);
    float diff = 0.0f;
    for (size_t i = 24000; i < 48000; ++i)
        diff += std::abs (l[i] - r[i]);
    CHECK (diff / 24000.0f > 0.05f);
}
