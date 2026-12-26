#pragma once

// Voice filters, all zero-delay-feedback (topology-preserving transform)
// designs so they stay stable and in tune under fast modulation.

#include "Math.h"

#include <array>

namespace gs2::dsp
{
    // Resonance (0..1) -> ladder feedback. Just past 4 the ladder self-oscillates.
    inline float ladderFeedback (float reso) noexcept { return 4.15f * clamp01 (reso); }

    // Resonance (0..1) -> SVF damping (2 = no resonance, ~0 = ringing)
    inline float svfDamping (float reso) noexcept { return 2.0f * (1.0f - 0.985f * clamp01 (reso)); }

    /**
        4-pole transistor/OTA-style ladder low-pass (24 dB/oct).

        The feedback loop is solved without a unit delay. A tanh-like saturator
        then shapes the input+feedback sum, which gives the classic soft, warm
        resonance and keeps self-oscillation bounded. Part of the passband loss
        at high resonance is compensated, but the bass thinning that the
        original circuits have is kept on purpose.
    */
    class Ladder
    {
    public:
        void reset() noexcept { s = {}; }

        // g = prewarp(cutoff), k = ladderFeedback(reso). x is the (already driven) input.
        float process (float x, float g, float k) noexcept
        {
            const float inv = 1.0f / (1.0f + g);
            const float G = g * inv;
            const float G2 = G * G;
            const float G4 = G2 * G2;

            // Output of the 4 linear stages given input u: y4 = G^4 u + S
            const float S = (G2 * G * s[0] + G2 * s[1] + G * s[2] + s[3]) * inv;
            const float in = x * (1.0f + 0.5f * k);
            const float y4 = (G4 * in + S) / (1.0f + k * G4);

            float v = fastTanh (in - k * y4);
            for (auto& state : s)
            {
                const float a = (v - state) * G;
                const float y = a + state;
                state = y + a;
                v = y;
            }
            return v;
        }

    private:
        std::array<float, 4> s {};
    };

    /** State-variable filter (2-pole, 12 dB/oct) with simultaneous outputs */
    class Svf
    {
    public:
        struct Out
        {
            float low, band, high;
        };

        void reset() noexcept { ic1 = ic2 = 0.0f; }

        // g = prewarp(cutoff), k = damping (2 = Butterworth-ish flat, lower = resonant)
        Out process (float v0, float g, float k) noexcept
        {
            const float a1 = 1.0f / (1.0f + g * (g + k));
            const float a2 = g * a1;
            const float a3 = g * a2;
            const float v3 = v0 - ic2;
            const float v1 = a1 * ic1 + a2 * v3;
            const float v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1;
            ic2 = 2.0f * v2 - ic2;
            return { v2, v1, v0 - k * v1 - v2 };
        }

    private:
        float ic1 = 0.0f, ic2 = 0.0f;
    };

    /** One-pole low-pass, TPT form. Used for tone controls and DC blocking. */
    class OnePole
    {
    public:
        void reset (float value = 0.0f) noexcept { s = value; }

        float lowpass (float x, float G) noexcept // G = g / (1 + g)
        {
            const float v = (x - s) * G;
            const float y = v + s;
            s = y + v;
            return y;
        }

        float highpass (float x, float G) noexcept { return x - lowpass (x, G); }

        static float coeff (float cutoffHz, float sampleRate) noexcept
        {
            const float g = prewarp (cutoffHz, sampleRate);
            return g / (1.0f + g);
        }

    private:
        float s = 0.0f;
    };

    /** Linear per-sample ramp toward a target set on the control grid */
    struct Ramp
    {
        float value = 0.0f;
        float target = 0.0f;
        float step = 0.0f;

        void snap (float v) noexcept
        {
            value = target = v;
            step = 0.0f;
        }

        void set (float newTarget, int samples) noexcept
        {
            value = target; // the previous ramp has finished on the grid
            target = newTarget;
            step = (target - value) / static_cast<float> (samples > 0 ? samples : 1);
        }

        float next() noexcept
        {
            const float v = value;
            value += step;
            return v;
        }
    };
} // namespace gs2::dsp
