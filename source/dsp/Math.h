#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace gs2::dsp
{
    inline constexpr float kPi = 3.14159265358979323846f;
    inline constexpr float kTwoPi = 2.0f * kPi;
    inline constexpr float kHalfPi = 0.5f * kPi;

    inline float clamp01 (float x) noexcept { return std::clamp (x, 0.0f, 1.0f); }
    inline float lerp (float a, float b, float t) noexcept { return a + (b - a) * t; }
    inline float dbToGain (float db) noexcept { return std::pow (10.0f, db * 0.05f); }
    inline float semitonesToRatio (float st) noexcept { return std::exp2 (st * (1.0f / 12.0f)); }
    inline float midiToHz (float note) noexcept { return 440.0f * std::exp2 ((note - 69.0f) * (1.0f / 12.0f)); }

    // Smooth saturator: a Padé approximant of tanh, accurate to ~1e-3 for |x| < 3
    // and clamped beyond that so it never exceeds +-1.
    inline float fastTanh (float x) noexcept
    {
        x = std::clamp (x, -3.0f, 3.0f);
        const float x2 = x * x;
        return x * (27.0f + x2) / (27.0f + 9.0f * x2);
    }

    // tan(x) for 0 <= x < pi/2, used for filter prewarping. Rational
    // approximation, relative error < 0.1% up to ~1.4 rad (Nyquist * 0.9).
    inline float fastTan (float x) noexcept
    {
        const float x2 = x * x;
        return x * (105.0f - 10.0f * x2) / (105.0f - 45.0f * x2 + x2 * x2);
    }

    // Filter coefficient g = tan(pi * fc / fs), with fc clamped below Nyquist
    inline float prewarp (float cutoffHz, float sampleRate) noexcept
    {
        const float w = kPi * std::clamp (cutoffHz, 5.0f, sampleRate * 0.45f) / sampleRate;
        return std::tan (w);
    }

    // 2-sample polynomial band-limited step residual (PolyBLEP).
    // t = phase in [0,1), dt = phase increment per sample.
    inline float polyBlep (float t, float dt) noexcept
    {
        if (t < dt)
        {
            t /= dt;
            return t + t - t * t - 1.0f;
        }
        if (t > 1.0f - dt)
        {
            t = (t - 1.0f) / dt;
            return t * t + t + t + 1.0f;
        }
        return 0.0f;
    }

    // Integrated PolyBLEP (PolyBLAMP) for slope discontinuities (triangle corners)
    inline float polyBlamp (float t, float dt) noexcept
    {
        if (t < dt)
        {
            t = t / dt - 1.0f;
            return -(1.0f / 3.0f) * t * t * t;
        }
        if (t > 1.0f - dt)
        {
            t = (t - 1.0f) / dt + 1.0f;
            return (1.0f / 3.0f) * t * t * t;
        }
        return 0.0f;
    }

    inline float wrap01 (float x) noexcept { return x - std::floor (x); }

    // Fast deterministic PRNG (xorshift32)
    struct Random
    {
        uint32_t state = 0x9E3779B9u;

        explicit Random (uint32_t seed = 0x9E3779B9u) noexcept : state (seed == 0 ? 0x9E3779B9u : seed) {}

        uint32_t nextU32() noexcept
        {
            state ^= state << 13;
            state ^= state >> 17;
            state ^= state << 5;
            return state;
        }

        // Uniform in [0, 1)
        float next01() noexcept { return static_cast<float> (nextU32() >> 8) * (1.0f / 16777216.0f); }
        // Uniform in [-1, 1)
        float nextBipolar() noexcept { return next01() * 2.0f - 1.0f; }
    };

    // One-pole smoothing coefficient for a time constant in seconds, applied
    // once every `interval` samples
    inline float onePoleCoeff (float seconds, float sampleRate, float interval = 1.0f) noexcept
    {
        if (seconds <= 0.0f)
            return 1.0f;
        return 1.0f - std::exp (-interval / (seconds * sampleRate));
    }

    // Envelope / LFO curve: maps progress t in [0,1] to [0,1].
    // bend 0 = linear, > 0 = fast start (concave), < 0 = slow start (convex).
    inline float bendCurve (float t, float bend) noexcept
    {
        if (std::abs (bend) < 1.0e-3f)
            return t;
        const float q = std::exp (-bend * 3.5f);
        return t / (t + q * (1.0f - t));
    }
} // namespace gs2::dsp
