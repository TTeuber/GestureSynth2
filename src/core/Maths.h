#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace gs
{
inline constexpr float kPi = 3.14159265358979f;
inline constexpr float kTwoPi = 2.0f * kPi;

inline float clamp01 (float x) { return x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x); }
inline float lerp (float a, float b, float t) { return a + (b - a) * t; }
inline float semitones (float st) { return std::exp2 (st * (1.0f / 12.0f)); }
inline float midiToHz (float note) { return 440.0f * semitones (note - 69.0f); }
inline float dbToGain (float db) { return std::pow (10.0f, db * 0.05f); }

// Pade approximant of tanh, clamped where it stops being accurate.
inline float softTanh (float x)
{
    x = std::clamp (x, -3.0f, 3.0f);
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

// The one curve used by envelope stages, LFO segments and response curves, and
// mirrored exactly by curve() in ui/src/maths.ts. c runs -1..1: positive starts
// fast and settles, negative starts slow, 0 is a straight line.
inline float curve (float t, float c)
{
    const float k = c * 6.0f;
    if (std::abs (k) < 0.01f)
        return t;
    return (1.0f - std::exp (-k * t)) / (1.0f - std::exp (-k));
}

// xorshift, small and good enough for noise, drift and random modulation.
struct Random
{
    uint32_t state = 0x9e3779b9u;

    uint32_t next()
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    }
    float uni() { return float (next() >> 8) * (1.0f / 16777216.0f); } // 0..1
    float bi() { return uni() * 2.0f - 1.0f; }                          // -1..1

    // The same input always gives the same output, for song-locked randomness.
    static float hash (int64_t step, uint32_t seed)
    {
        auto x = uint64_t (step) * 0x9e3779b97f4a7c15ull + seed;
        x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
        x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
        x ^= x >> 31;
        return float (x >> 40) * (1.0f / 8388608.0f) - 1.0f;
    }
};

// A value that glides linearly to its next target over one control tick.
struct Ramp
{
    float value = 0.0f, step = 0.0f;

    void snap (float v) { value = v; step = 0.0f; }
    void to (float target, float invSamples) { step = (target - value) * invSamples; }
    float next() { return value += step; }
};
} // namespace gs
