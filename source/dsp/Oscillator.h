#pragma once

// The DCO: a stack of up to 8 band-limited saw/pulse oscillators (unison)
// plus a morphing sub-oscillator, rendered in stereo. Parameters arrive on the
// engine's control grid and are ramped per sample so modulation never zips.

#include "Math.h"

#include <array>

namespace gs2::dsp
{
    class Dco
    {
    public:
        static constexpr int kMaxUnison = 8;

        struct Targets
        {
            float hz = 440.0f;     // centre pitch
            float shape = 0.0f;    // 0 saw .. 1 pulse (equal-power blend; both at 0.5)
            float pw = 0.5f;       // pulse duty 0.5 .. 0.95
            float level = 1.0f;
            float subLevel = 0.0f;
            float subShape = 2.0f / 3.0f; // sine, triangle, square, saw
            float subDivide = 2.0f;       // 2 = one octave down, 4 = two
            int unison = 1;
            float detuneCents = 0.0f;     // total spread across the stack
            float spread = 0.0f;          // stereo width of the stack
            std::array<float, kMaxUnison> driftCents {};
        };

        void prepare (float sampleRate) noexcept
        {
            sr = sampleRate;
            invSr = 1.0f / sampleRate;
        }

        /** Called when a voice starts from silence. Unison stacks get random phases so they never phase-cancel. */
        void start (Random& rng, const Targets& t) noexcept
        {
            if (t.unison > 1)
                for (auto& p : phase)
                    p = rng.next01();
            computeTargets (t);
            current = target;
            clearSteps();
        }

        /** Jump straight to the given targets with no ramp */
        void snapTo (const Targets& t) noexcept
        {
            computeTargets (t);
            current = target;
            clearSteps();
        }

        /**
            Sets new targets, reached linearly over the next rampSamples samples.
            Parameters are updated on a fixed control grid, so `current` is snapped
            to the previous target first to stop rounding drift accumulating.
        */
        void setTargets (const Targets& t, int rampSamples) noexcept
        {
            current = target;
            computeTargets (t);
            const float inv = 1.0f / static_cast<float> (std::max (1, rampSamples));
            for (int u = 0; u < kMaxUnison; ++u)
            {
                step.dt[u] = (target.dt[u] - current.dt[u]) * inv;
                step.gainL[u] = (target.gainL[u] - current.gainL[u]) * inv;
                step.gainR[u] = (target.gainR[u] - current.gainR[u]) * inv;
            }
            step.sawGain = (target.sawGain - current.sawGain) * inv;
            step.pulseGain = (target.pulseGain - current.pulseGain) * inv;
            step.pw = (target.pw - current.pw) * inv;
            step.subGain = (target.subGain - current.subGain) * inv;
            step.subShape = (target.subShape - current.subShape) * inv;
            step.subDt = (target.subDt - current.subDt) * inv;
            current.unison = target.unison;
        }

        float centreHz() const noexcept { return centre; }

        /** Adds n samples into left/right. n must not run past the current ramp. */
        void render (float* left, float* right, int n) noexcept
        {
            if (n <= 0)
                return;
            const int voices = current.unison;
            const float fn = static_cast<float> (n);

            for (int u = 0; u < voices; ++u)
            {
                float ph = phase[u];
                float dt = current.dt[u];
                const float dtStep = step.dt[u];
                float gl = current.gainL[u];
                float gr = current.gainR[u];
                const float glStep = step.gainL[u];
                const float grStep = step.gainR[u];
                float sawG = current.sawGain;
                float pulseG = current.pulseGain;
                float pw = current.pw;

                for (int i = 0; i < n; ++i)
                {
                    const float blep = polyBlep (ph, dt);
                    const float saw = 2.0f * ph - 1.0f - blep;
                    float pulse = (ph < pw ? 1.0f : -1.0f) + blep - polyBlep (wrap01 (ph + 1.0f - pw), dt);
                    pulse -= 2.0f * pw - 1.0f; // remove DC, like the AC-coupled original
                    const float out = saw * sawG + pulse * pulseG;
                    left[i] += out * gl;
                    right[i] += out * gr;

                    ph += dt;
                    if (ph >= 1.0f)
                        ph -= 1.0f;
                    dt += dtStep;
                    gl += glStep;
                    gr += grStep;
                    sawG += step.sawGain;
                    pulseG += step.pulseGain;
                    pw += step.pw;
                }
                phase[u] = ph;
            }

            // Sub-oscillator: centred and not detuned, so the low end stays solid
            float subG = current.subGain;
            if (subG > 1.0e-5f || target.subGain > 1.0e-5f)
            {
                float sdt = current.subDt;
                float shape = current.subShape;
                for (int i = 0; i < n; ++i)
                {
                    const float out = subSample (subPhase, sdt, shape) * subG;
                    left[i] += out;
                    right[i] += out;
                    subPhase += sdt;
                    if (subPhase >= 1.0f)
                        subPhase -= 1.0f;
                    sdt += step.subDt;
                    shape += step.subShape;
                    subG += step.subGain;
                }
            }
            else
            {
                // Keep the sub running in phase even while silent
                subPhase = wrap01 (subPhase + current.subDt * fn);
            }

            // Advance the ramps
            for (int u = 0; u < kMaxUnison; ++u)
            {
                current.dt[u] += step.dt[u] * fn;
                current.gainL[u] += step.gainL[u] * fn;
                current.gainR[u] += step.gainR[u] * fn;
            }
            current.sawGain += step.sawGain * fn;
            current.pulseGain += step.pulseGain * fn;
            current.pw += step.pw * fn;
            current.subGain += step.subGain * fn;
            current.subShape += step.subShape * fn;
            current.subDt += step.subDt * fn;
        }

    private:
        static constexpr float kSqrt2 = 1.41421356f;

        void clearSteps() noexcept
        {
            for (int u = 0; u < kMaxUnison; ++u)
                step.dt[u] = step.gainL[u] = step.gainR[u] = 0.0f;
            step.sawGain = step.pulseGain = step.pw = 0.0f;
            step.subGain = step.subShape = step.subDt = 0.0f;
        }

        void computeTargets (const Targets& t) noexcept
        {
            centre = t.hz;
            const int n = std::clamp (t.unison, 1, kMaxUnison);
            target.unison = n;
            const float norm = 1.0f / std::sqrt (static_cast<float> (n));
            for (int u = 0; u < kMaxUnison; ++u)
            {
                // Spread positions symmetrically in [-1, 1]
                const float pos = n == 1 ? 0.0f : (static_cast<float> (u) / static_cast<float> (n - 1)) * 2.0f - 1.0f;
                const float cents = pos * t.detuneCents * 0.5f + t.driftCents[static_cast<size_t> (u)];
                const float hz = t.hz * std::exp2 (cents * (1.0f / 1200.0f));
                target.dt[u] = std::clamp (hz * invSr, 0.0f, 0.45f);
                const float pan = pos * std::clamp (t.spread, 0.0f, 1.0f);
                const float angle = (pan + 1.0f) * 0.25f * kPi;
                target.gainL[u] = std::cos (angle) * kSqrt2 * norm;
                target.gainR[u] = std::sin (angle) * kSqrt2 * norm;
            }
            const float s = clamp01 (t.shape);
            target.sawGain = std::cos (s * kHalfPi) * t.level;
            target.pulseGain = std::sin (s * kHalfPi) * t.level;
            target.pw = std::clamp (t.pw, 0.05f, 0.95f);
            target.subGain = t.subLevel;
            target.subShape = clamp01 (t.subShape) * 3.0f;
            target.subDt = std::clamp (t.hz * invSr / t.subDivide, 0.0f, 0.45f);
        }

        static float subSample (float ph, float dt, float shape) noexcept
        {
            // shape 0..3 morphs sine -> triangle -> square -> saw
            const int seg = std::min (2, static_cast<int> (shape));
            const float frac = shape - static_cast<float> (seg);
            auto wave = [&] (int which) noexcept -> float {
                switch (which)
                {
                    case 0: return std::sin (kTwoPi * ph);
                    case 1:
                    {
                        float tri = ph < 0.5f ? 4.0f * ph - 1.0f : 3.0f - 4.0f * ph;
                        tri += 4.0f * dt * (polyBlamp (ph, dt) - polyBlamp (wrap01 (ph + 0.5f), dt));
                        return tri;
                    }
                    case 2: return (ph < 0.5f ? 1.0f : -1.0f) + polyBlep (ph, dt) - polyBlep (wrap01 (ph + 0.5f), dt);
                    default: return 2.0f * ph - 1.0f - polyBlep (ph, dt);
                }
            };
            if (frac < 1.0e-4f)
                return wave (seg);
            return wave (seg) * (1.0f - frac) + wave (seg + 1) * frac;
        }

        struct State
        {
            int unison = 1;
            float dt[kMaxUnison] {};
            float gainL[kMaxUnison] {};
            float gainR[kMaxUnison] {};
            float sawGain = 1.0f;
            float pulseGain = 0.0f;
            float pw = 0.5f;
            float subGain = 0.0f;
            float subShape = 2.0f;
            float subDt = 0.0f;
        };


        float sr = 48000.0f;
        float invSr = 1.0f / 48000.0f;
        float phase[kMaxUnison] {};
        float subPhase = 0.0f;
        State current, target, step;
        float centre = 440.0f;
    };

    // White noise through a tone control (dark .. bright), gain-compensated
    class Noise
    {
    public:
        void prepare (float sampleRate) noexcept { sr = sampleRate; }

        // Called on the control grid
        void setTargets (float level, float tone, int rampSamples) noexcept
        {
            const float fc = 300.0f * std::pow (60.0f, clamp01 (tone));
            coeff = 1.0f - std::exp (-kTwoPi * std::min (fc, sr * 0.45f) / sr);
            const float comp = std::sqrt ((2.0f - coeff) / coeff) * 0.35f;
            gain = targetGain;
            targetGain = level * comp;
            gainStep = (targetGain - gain) / static_cast<float> (std::max (1, rampSamples));
        }

        void render (float* left, float* right, int n, Random& rng) noexcept
        {
            if (gain <= 1.0e-5f && targetGain <= 1.0e-5f)
                return;
            float g = gain;
            for (int i = 0; i < n; ++i)
            {
                state += coeff * (rng.nextBipolar() - state);
                const float out = state * g;
                left[i] += out;
                right[i] += out;
                g += gainStep;
            }
            gain = g;
        }

    private:
        float sr = 48000.0f;
        float state = 0.0f;
        float coeff = 0.1f;
        float gain = 0.0f, targetGain = 0.0f, gainStep = 0.0f;
    };
} // namespace gs2::dsp
