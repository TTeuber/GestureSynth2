#pragma once

#include "Maths.h"

namespace gs
{
// Difference between a band-limited step (a cubic B-spline, integrated) and an
// ideal one, x samples after the edge. Adding it to a naive waveform at each edge
// removes the aliasing a hard edge would cause.
inline float stepResidual (float x)
{
    const float a = std::abs (x);
    if (a >= 2.0f)
        return 0.0f;
    float r;
    if (a >= 1.0f)
    {
        const float b = 2.0f - a;
        r = b * b * b * b * (1.0f / 24.0f);
    }
    else
    {
        r = 0.5f - a * (2.0f / 3.0f) + a * a * a * (1.0f / 3.0f) - a * a * a * a * 0.125f;
    }
    return x < 0.0f ? r : -r;
}

// Residual of an edge at phase 0, for a phase in 0..1 moving at dt per sample.
inline float edge (float phase, float dt)
{
    if (phase < 2.0f * dt)
        return stepResidual (phase / dt);
    if (phase > 1.0f - 2.0f * dt)
        return stepResidual ((phase - 1.0f) / dt);
    return 0.0f;
}

inline float wrap (float p) { return p >= 1.0f ? p - 1.0f : (p < 0.0f ? p + 1.0f : p); }

inline float sawWave (float phase, float dt)
{
    return 2.0f * phase - 1.0f - 2.0f * edge (phase, dt);
}

// High for `width` of the cycle, with the offset that width would add removed.
inline float pulseWave (float phase, float dt, float width)
{
    const float naive = phase < width ? 1.0f : -1.0f;
    return naive + 2.0f * edge (phase, dt) - 2.0f * edge (wrap (phase - width), dt) - (2.0f * width - 1.0f);
}

// Morphs sine, triangle, square, saw as shape goes 0..1.
inline float subWave (float phase, float dt, float shape)
{
    const float s = shape * 3.0f;
    const auto sine = [&] { return std::sin (kTwoPi * phase); };
    const auto triangle = [&] { return phase < 0.25f ? 4.0f * phase : (phase < 0.75f ? 2.0f - 4.0f * phase : 4.0f * phase - 4.0f); };
    const auto square = [&] { return pulseWave (phase, dt, 0.5f); };
    const auto saw = [&] { return -sawWave (phase, dt); };

    if (s <= 1.0f)
        return lerp (sine(), triangle(), s);
    if (s <= 2.0f)
        return lerp (triangle(), square(), s - 1.0f);
    return lerp (square(), saw(), s - 2.0f);
}
} // namespace gs
