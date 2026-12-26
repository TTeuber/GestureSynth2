#pragma once

// Power-of-two ring buffer with fractional reads. Memory is allocated in
// prepare() only, never on the audio thread.

#include "Math.h"

#include <vector>

namespace gs2::dsp
{
    class DelayLine
    {
    public:
        void prepare (int maxDelaySamples)
        {
            int size = 1;
            while (size < maxDelaySamples + 4)
                size <<= 1;
            buffer.assign (static_cast<size_t> (size), 0.0f);
            mask = size - 1;
            write = 0;
        }

        void clear() noexcept { std::fill (buffer.begin(), buffer.end(), 0.0f); }

        int maxDelay() const noexcept { return mask - 3; }

        void push (float x) noexcept
        {
            buffer[static_cast<size_t> (write)] = x;
            write = (write + 1) & mask;
        }

        // Sample written `d` pushes ago (d >= 1)
        float tap (int d) const noexcept { return buffer[static_cast<size_t> ((write - d) & mask)]; }

        float readLinear (float d) const noexcept
        {
            d = std::clamp (d, 1.0f, static_cast<float> (maxDelay()));
            const int i = static_cast<int> (d);
            const float frac = d - static_cast<float> (i);
            const float a = tap (i);
            return a + (tap (i + 1) - a) * frac;
        }

        // 4-point Hermite interpolation: smooth enough for modulated delays
        float readCubic (float d) const noexcept
        {
            d = std::clamp (d, 2.0f, static_cast<float> (maxDelay() - 1));
            const int i = static_cast<int> (d);
            const float t = d - static_cast<float> (i);
            const float xm1 = tap (i - 1), x0 = tap (i), x1 = tap (i + 1), x2 = tap (i + 2);
            const float c1 = 0.5f * (x1 - xm1);
            const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
            const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
            return ((c3 * t + c2) * t + c1) * t + x0;
        }

    private:
        std::vector<float> buffer;
        int mask = 0;
        int write = 0;
    };

    /** Smooth on/off for an effect: fades the wet signal instead of clicking */
    struct Enabler
    {
        float gain = 0.0f;
        float step = 0.0f;
        bool on = false;

        void set (bool enabled, float sampleRate) noexcept
        {
            on = enabled;
            step = 1.0f / (0.03f * sampleRate);
        }

        float next() noexcept
        {
            gain = on ? std::min (1.0f, gain + step) : std::max (0.0f, gain - step);
            return gain;
        }

        bool idle() const noexcept { return ! on && gain <= 0.0f; }
    };
} // namespace gs2::dsp
