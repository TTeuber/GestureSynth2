#pragma once

// Juno-style stereo chorus: one triangle LFO sweeps a short delay on each side
// in opposite directions, and the wet signal is darkened like a BBD line.
// Summed with the dry signal this gives the wide, gently moving ensemble.

#include "DelayLine.h"
#include "Filters.h"

namespace gs2::dsp
{
    class Chorus
    {
    public:
        struct Settings
        {
            bool on = true;
            float rate = 0.5f;  // Hz
            float depth = 0.5f; // 0..1
            float mix = 0.5f;   // 0..1
        };

        void prepare (float sampleRate)
        {
            sr = sampleRate;
            left.prepare (static_cast<int> (0.012f * sampleRate) + 8);
            right.prepare (static_cast<int> (0.012f * sampleRate) + 8);
            toneG = OnePole::coeff (8500.0f, sampleRate);
            reset();
        }

        void reset() noexcept
        {
            left.clear();
            right.clear();
            lpL.reset();
            lpR.reset();
            phase = 0.0f;
            enabler.gain = enabler.on ? 1.0f : 0.0f;
        }

        void set (const Settings& s, int rampSamples) noexcept
        {
            enabler.set (s.on, sr);
            rate = s.rate;
            mix.set (s.mix, rampSamples);
            depth.set (s.depth, rampSamples);
        }

        void process (float* l, float* r, int n) noexcept
        {
            if (enabler.idle())
            {
                // Keep the lines filled so switching on doesn't start from silence
                for (int i = 0; i < n; ++i)
                {
                    left.push (l[i]);
                    right.push (r[i]);
                }
                mix.value = mix.target;
                depth.value = depth.target;
                return;
            }

            const float inc = rate / sr;
            const float msToSamples = sr * 0.001f;
            for (int i = 0; i < n; ++i)
            {
                phase += inc;
                if (phase >= 1.0f)
                    phase -= 1.0f;
                const float tri = 4.0f * std::abs (phase - 0.5f) - 1.0f;
                const float sweep = (0.2f + 1.8f * depth.next()) * tri;
                const float wetL = lpL.lowpass (left.readCubic ((3.5f + sweep) * msToSamples), toneG);
                const float wetR = lpR.lowpass (right.readCubic ((3.5f - sweep) * msToSamples), toneG);
                left.push (l[i]);
                right.push (r[i]);

                const float m = mix.next() * enabler.next();
                const float norm = 1.0f / (1.0f + 0.5f * m);
                l[i] = (l[i] + m * wetL) * norm;
                r[i] = (r[i] + m * wetR) * norm;
            }
        }

    private:
        float sr = 48000.0f;
        DelayLine left, right;
        OnePole lpL, lpR;
        float toneG = 0.5f;
        float phase = 0.0f;
        float rate = 0.5f;
        Ramp mix, depth;
        Enabler enabler;
    };
} // namespace gs2::dsp
