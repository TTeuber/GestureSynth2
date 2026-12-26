#pragma once

// Lush stereo reverb: pre-delay and low cut, input diffusion, then an 8-line
// feedback delay network with Hadamard mixing, per-line damping and slow
// delay modulation so long tails stay smooth instead of ringing metallic.

#include "DelayLine.h"
#include "Filters.h"

#include <array>

namespace gs2::dsp
{
    class Reverb
    {
    public:
        static constexpr int kLines = 8;

        struct Settings
        {
            bool on = false;
            float size = 0.6f;      // 0..1
            float decay = 3.0f;     // seconds (RT60)
            float dampHz = 7000.0f;
            float preDelayMs = 10.0f;
            float mod = 0.3f;       // 0..1
            float lowCutHz = 100.0f;
            float mix = 0.25f;
        };

        void prepare (float sampleRate)
        {
            sr = sampleRate;
            for (auto& line : lines)
                line.prepare (static_cast<int> (0.2f * sampleRate));
            pre.prepare (static_cast<int> (0.26f * sampleRate));
            for (size_t i = 0; i < diffusers.size(); ++i)
                diffusers[i].prepare (static_cast<int> (kDiffuseMs[i % 4] * 1.1f * 0.001f * sampleRate) + 4);
            sizeCoeff = 1.0f - std::exp (-1.0f / (0.25f * sampleRate));
            reset();
        }

        void reset() noexcept
        {
            for (auto& line : lines)
                line.clear();
            pre.clear();
            for (auto& d : diffusers)
                d.clear();
            for (auto& f : damp)
                f.reset();
            lowL.reset();
            lowR.reset();
            scale = targetScale;
            enabler.gain = enabler.on ? 1.0f : 0.0f;
        }

        void set (const Settings& s, int rampSamples) noexcept
        {
            const bool wasIdle = enabler.idle();
            enabler.set (s.on, sr);
            targetScale = 0.35f + 1.25f * clamp01 (s.size);
            if (wasIdle)
                scale = targetScale;
            decay = std::max (0.05f, s.decay);
            dampG = OnePole::coeff (s.dampHz, sr);
            lowG = OnePole::coeff (s.lowCutHz, sr);
            preDelay = std::max (1.0f, s.preDelayMs * 0.001f * sr);
            modDepth = s.mod * 0.0012f * sr;
            mix.set (s.mix, rampSamples);
        }

        void process (float* l, float* r, int n) noexcept
        {
            if (enabler.idle())
            {
                mix.value = mix.target;
                return;
            }

            // Decay gains for the current (smoothed) line lengths
            std::array<float, kLines> length {}, gain {};
            for (int i = 0; i < kLines; ++i)
            {
                length[static_cast<size_t> (i)] = kLineMs[i] * 0.001f * sr * scale;
                gain[static_cast<size_t> (i)] = std::pow (10.0f, -3.0f * length[static_cast<size_t> (i)] / (decay * sr));
            }

            const float modInc = 0.11f / sr;
            for (int s = 0; s < n; ++s)
            {
                scale += (targetScale - scale) * sizeCoeff;
                modPhase += modInc;
                if (modPhase >= 1.0f)
                    modPhase -= 1.0f;

                const float e = enabler.next();
                pre.push (0.5f * (l[s] + r[s]) * e);
                const float in = pre.readLinear (preDelay);
                float inL = lowL.highpass (in, lowG);
                float inR = lowR.highpass (in, lowG);
                for (int d = 0; d < 4; ++d)
                {
                    inL = diffuse (diffusers[static_cast<size_t> (d)], inL, kDiffuseMs[d]);
                    inR = diffuse (diffusers[static_cast<size_t> (d + 4)], inR, kDiffuseMs[d] * 1.07f);
                }

                // Read the lines (two of them modulated in quadrature)
                std::array<float, kLines> y {};
                for (int i = 0; i < kLines; ++i)
                {
                    float d = length[static_cast<size_t> (i)];
                    if (i == 1)
                        d += modDepth * std::sin (kTwoPi * modPhase);
                    else if (i == 6)
                        d += modDepth * std::cos (kTwoPi * modPhase * 1.3f);
                    y[static_cast<size_t> (i)] = damp[static_cast<size_t> (i)].lowpass (lines[static_cast<size_t> (i)].readCubic (d), dampG);
                }

                const float outL = (y[0] - y[2] + y[4] - y[6] + y[1] * 0.5f) * kOutScale;
                const float outR = (y[1] - y[3] + y[5] - y[7] + y[2] * 0.5f) * kOutScale;

                hadamard (y);
                for (int i = 0; i < kLines; ++i)
                {
                    const float inject = (i & 1) == 0 ? inL : inR;
                    lines[static_cast<size_t> (i)].push (inject * kInScale + y[static_cast<size_t> (i)] * gain[static_cast<size_t> (i)]);
                }

                const float m = mix.next();
                l[s] += m * outL;
                r[s] += m * outR;
            }
        }

    private:
        static constexpr float kLineMs[kLines] = { 29.7f, 37.1f, 41.1f, 47.9f, 53.3f, 61.1f, 67.7f, 73.9f };
        static constexpr float kDiffuseMs[4] = { 4.77f, 3.59f, 12.73f, 9.31f };
        static constexpr float kInScale = 0.5f;
        static constexpr float kOutScale = 0.45f;

        float diffuse (DelayLine& line, float x, float ms) const noexcept
        {
            constexpr float g = 0.62f;
            const float d = line.tap (std::max (1, static_cast<int> (ms * 0.001f * sr)));
            const float v = x + g * d;
            line.push (v);
            return d - g * v;
        }

        static void hadamard (std::array<float, kLines>& x) noexcept
        {
            for (int h = 1; h < kLines; h <<= 1)
                for (int i = 0; i < kLines; i += h << 1)
                    for (int j = i; j < i + h; ++j)
                    {
                        const float a = x[static_cast<size_t> (j)], b = x[static_cast<size_t> (j + h)];
                        x[static_cast<size_t> (j)] = a + b;
                        x[static_cast<size_t> (j + h)] = a - b;
                    }
            constexpr float norm = 0.35355339f; // 1 / sqrt(8)
            for (auto& v : x)
                v *= norm;
        }

        float sr = 48000.0f;
        std::array<DelayLine, kLines> lines;
        DelayLine pre;
        std::array<DelayLine, 8> diffusers;
        std::array<OnePole, kLines> damp;
        OnePole lowL, lowR;
        float dampG = 0.5f, lowG = 0.01f;
        float scale = 1.0f, targetScale = 1.0f, sizeCoeff = 0.001f;
        float decay = 3.0f, preDelay = 1.0f, modDepth = 0.0f, modPhase = 0.0f;
        Ramp mix;
        Enabler enabler;
    };
} // namespace gs2::dsp
