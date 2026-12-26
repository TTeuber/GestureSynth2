#pragma once

#include "Maths.h"

#include <array>

namespace gs
{
struct LfoPoint
{
    float x = 0.0f, y = 0.0f, c = 0.0f; // position 0..1, value 0..1, curve to the next point -1..1

    bool operator== (const LfoPoint&) const = default;
};

// A hand-drawn LFO cycle: up to 16 points, the first at x = 0 and the last at x = 1.
struct LfoShape
{
    static constexpr int kMaxPoints = 16;

    std::array<LfoPoint, kMaxPoints> points {};
    int count = 0;

    bool operator== (const LfoShape&) const = default;

    static LfoShape sine()
    {
        LfoShape s;
        s.count = 5;
        s.points[0] = { 0.0f, 0.5f, 0.28f };
        s.points[1] = { 0.25f, 1.0f, -0.28f };
        s.points[2] = { 0.5f, 0.5f, 0.28f };
        s.points[3] = { 0.75f, 0.0f, -0.28f };
        s.points[4] = { 1.0f, 0.5f, 0.0f };
        return s;
    }

    // Puts anything read from a file or the UI into a state the engine can trust.
    void sanitise()
    {
        count = std::clamp (count, 0, kMaxPoints);
        if (count < 2)
        {
            *this = sine();
            return;
        }
        float previous = 0.0f;
        for (int i = 0; i < count; ++i)
        {
            auto& p = points[size_t (i)];
            const auto safe = [] (float v, float fallback) { return std::isfinite (v) ? v : fallback; };
            p.x = std::clamp (safe (p.x, previous), previous, 1.0f);
            p.y = clamp01 (safe (p.y, 0.5f));
            p.c = std::clamp (safe (p.c, 0.0f), -1.0f, 1.0f);
            previous = p.x;
        }
        points[0].x = 0.0f;
        points[size_t (count - 1)].x = 1.0f;
        for (int i = count; i < kMaxPoints; ++i)
            points[size_t (i)] = {};
    }

    float at (float phase) const // 0..1
    {
        for (int i = 0; i + 1 < count; ++i)
        {
            const auto& a = points[size_t (i)];
            const auto& b = points[size_t (i + 1)];
            if (phase < b.x || i + 2 == count)
            {
                const float width = b.x - a.x;
                const float t = width > 1.0e-6f ? clamp01 ((phase - a.x) / width) : 1.0f;
                return lerp (a.y, b.y, curve (t, a.c));
            }
        }
        return 0.5f;
    }
};

// The shape rendered to a table on the message thread, so the engine only interpolates.
struct LfoTable
{
    static constexpr int kSize = 512;
    std::array<float, kSize + 1> values {};

    void render (const LfoShape& shape)
    {
        for (int i = 0; i <= kSize; ++i)
            values[size_t (i)] = shape.at (float (i) / float (kSize)) * 2.0f - 1.0f;
    }
    float at (float phase) const
    {
        const float p = phase * float (kSize);
        const int i = std::clamp (int (p), 0, kSize - 1);
        return lerp (values[size_t (i)], values[size_t (i + 1)], p - float (i));
    }
};

enum class LfoMode { shape, sampleHold, drift };
enum class LfoTrigger { free, note, song };

struct LfoSettings
{
    LfoMode mode = LfoMode::shape;
    LfoTrigger trigger = LfoTrigger::free;
    double cyclesPerSecond = 1.0;
    double songCycles = 0.0; // position in cycles, used when the trigger is song
    float phase = 0.0f;      // start offset
    float fade = 0.0f;       // seconds to fade in after a note starts
};

// One running LFO. Free and song LFOs share a single instance between all voices;
// note-triggered ones live in the voice.
class Lfo
{
public:
    void seed (uint32_t s) { random.state = s | 1u; seedValue = s; newRandom(); newRandom(); newRandom(); }
    void restart() { cycles = 0.0; newRandom(); }

    float tick (const LfoSettings& s, const LfoTable& table, float seconds)
    {
        const bool song = s.trigger == LfoTrigger::song;
        if (song)
        {
            cycles = s.songCycles;
        }
        else
        {
            const double before = std::floor (cycles);
            cycles += s.cyclesPerSecond * double (seconds);
            if (std::floor (cycles) != before)
                newRandom();
            if (cycles > 1.0e6)
                cycles -= 1.0e6;
        }

        const double position = cycles + double (s.phase);
        const double whole = std::floor (position);
        phase = float (position - whole);

        switch (s.mode)
        {
            case LfoMode::shape: return table.at (phase);
            case LfoMode::sampleHold: return song ? Random::hash (int64_t (whole), seedValue) : r1;
            case LfoMode::drift:
            {
                // Catmull-Rom through the random values: smooth, and it never clicks.
                const auto h = [&] (int o) { return Random::hash (int64_t (whole) + o, seedValue); };
                const float t = float (cycles - std::floor (cycles));
                return song ? smooth (h (-1), h (0), h (1), h (2), phase) : smooth (r0, r1, r2, r3, t);
            }
        }
        return 0.0f;
    }

    float currentPhase() const { return phase; }

private:
    static float smooth (float a, float b, float c, float d, float t)
    {
        const float v = b + 0.5f * t * (c - a + t * (2.0f * a - 5.0f * b + 4.0f * c - d + t * (3.0f * (b - c) + d - a)));
        return std::clamp (v, -1.0f, 1.0f);
    }
    void newRandom()
    {
        r0 = r1;
        r1 = r2;
        r2 = r3;
        r3 = random.bi();
    }

    Random random;
    uint32_t seedValue = 1;
    double cycles = 0.0;
    float phase = 0.0f, r0 = 0.0f, r1 = 0.0f, r2 = 0.0f, r3 = 0.0f;
};
} // namespace gs
