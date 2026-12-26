// Renders a short demo to a WAV file so the engine can be heard without a host.
// Hidden from the normal test run:  ./Tests "[.render]"   (writes gs2-demo.wav,
// or to the path in GS2_RENDER_PATH)

#include "EngineRig.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdio>
#include <cstdlib>
#include <string>

using namespace gs2;
using namespace gs2::test;

namespace
{
    void writeWav (const std::string& path, const std::vector<float>& l, const std::vector<float>& r)
    {
        FILE* f = std::fopen (path.c_str(), "wb");
        REQUIRE (f != nullptr);
        const auto frames = static_cast<uint32_t> (l.size());
        const uint32_t dataBytes = frames * 4;
        auto u32 = [f] (uint32_t v) { std::fwrite (&v, 4, 1, f); };
        auto u16 = [f] (uint16_t v) { std::fwrite (&v, 2, 1, f); };
        std::fwrite ("RIFF", 1, 4, f);
        u32 (36 + dataBytes);
        std::fwrite ("WAVEfmt ", 1, 8, f);
        u32 (16);
        u16 (1);
        u16 (2);
        u32 (static_cast<uint32_t> (kRate));
        u32 (static_cast<uint32_t> (kRate) * 4);
        u16 (4);
        u16 (16);
        std::fwrite ("data", 1, 4, f);
        u32 (dataBytes);
        for (size_t i = 0; i < l.size(); ++i)
        {
            const auto s16 = [] (float x) { return static_cast<int16_t> (std::lround (std::clamp (x, -1.0f, 1.0f) * 32767.0f)); };
            const int16_t frame[2] = { s16 (l[i]), s16 (r[i]) };
            std::fwrite (frame, 2, 2, f);
        }
        std::fclose (f);
    }

    void chord (Rig& rig, std::initializer_list<int> notes, double seconds, float velocity = 0.8f)
    {
        for (int n : notes)
            rig.engine.noteOn (1, n, velocity);
        rig.run (seconds * 0.85);
        for (int n : notes)
            rig.engine.noteOff (1, n, 0.0f);
        rig.run (seconds * 0.15);
    }
} // namespace

TEST_CASE ("render a demo", "[.render]")
{
    Rig rig;
    rig.set (P::Drift, 0.25f);

    // 1. Pad: detuned saws, slow filter envelope, chorus, delay and reverb
    rig.set (P::UniVoices, 3.0f);
    rig.set (P::UniDetune, 14.0f);
    rig.set (P::Cutoff, 900.0f);
    rig.set (P::Reso, 0.25f);
    rig.set (envParam (0, EnvField::Attack), 0.25f);
    rig.set (envParam (0, EnvField::Release), 1.2f);
    rig.set (envParam (1, EnvField::Attack), 0.6f);
    rig.set (envParam (1, EnvField::Decay), 1.5f);
    rig.set (P::DelayOn, 1.0f);
    rig.set (P::ReverbOn, 1.0f);
    rig.set (P::ReverbMix, 0.3f);
    rig.route (Src::Env2, P::Cutoff, 0.35f, false);
    rig.route (Src::Lfo2, P::OscPw, 0.2f);
    rig.run (0.05);
    chord (rig, { 48, 55, 60, 64 }, 2.4);
    chord (rig, { 45, 52, 57, 60 }, 2.4);
    chord (rig, { 41, 48, 53, 57, 60 }, 2.4);
    chord (rig, { 43, 50, 55, 59, 62 }, 2.4);
    rig.run (1.5);

    // 2. Arp: square bass-lead, snappy filter, ping-pong delay
    rig.set (P::UniVoices, 1.0f);
    rig.set (P::OscShape, 1.0f);
    rig.set (P::OscPw, 0.62f);
    rig.set (P::SubLevel, 0.5f);
    rig.set (P::Cutoff, 500.0f);
    rig.set (P::Reso, 0.55f);
    rig.set (envParam (0, EnvField::Attack), 0.002f);
    rig.set (envParam (0, EnvField::Release), 0.15f);
    rig.set (envParam (1, EnvField::Attack), 0.001f);
    rig.set (envParam (1, EnvField::Decay), 0.18f);
    rig.set (envParam (1, EnvField::Sustain), 0.0f);
    rig.set (P::ArpOn, 1.0f);
    rig.set (P::ArpMode, 2.0f);
    rig.set (P::ArpOctaves, 2.0f);
    rig.set (P::Tempo, 118.0f);
    rig.set (P::ReverbMix, 0.15f);
    rig.run (0.05);
    for (auto notes : { std::initializer_list<int> { 48, 51, 55 }, { 44, 48, 51 }, { 46, 50, 53 }, { 43, 47, 50 } })
    {
        for (int n : notes)
            rig.engine.noteOn (1, n, 0.9f);
        rig.run (2.0);
        for (int n : notes)
            rig.engine.noteOff (1, n, 0.0f);
    }
    rig.run (2.0);

    const char* env = std::getenv ("GS2_RENDER_PATH");
    const std::string path = env != nullptr ? env : "gs2-demo.wav";
    writeWav (path, rig.left, rig.right);
    WARN ("wrote " << path << " (" << rig.left.size() / static_cast<size_t> (kRate) << " s)");
}
