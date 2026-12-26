#pragma once

#include "Maths.h"

namespace gs
{
// Four cascaded one-pole stages with resonance fed back around all of them, the
// topology of the Juno's IR3109. Zero-delay feedback keeps it in tune up to the top
// octave, and the saturating input keeps self-oscillation musical.
struct LadderCoeffs
{
    float g = 0.1f;  // tan (pi * cutoff / sample rate)
    float k = 0.0f;  // resonance, 4 is the edge of self-oscillation
    float in = 1.0f; // input drive
    float out = 1.0f;

    static LadderCoeffs make (float cutoff, float resonance, float drive, float sampleRate)
    {
        LadderCoeffs c;
        c.g = std::tan (kPi * std::min (cutoff, sampleRate * 0.45f) / sampleRate);
        // Finer control near the top, just reaching self-oscillation at full.
        const float r = clamp01 (resonance);
        c.k = 4.25f * (1.0f - (1.0f - r) * (1.0f - 0.35f * r));
        const float d = clamp01 (drive);
        c.in = 0.5f * (1.0f + 9.0f * d * d);
        // Win back some of the level resonance and drive take away.
        c.out = (1.0f + 0.35f * c.k) / (0.5f * (1.0f + 3.2f * d));
        return c;
    }
};

class Ladder
{
public:
    void reset() { s1 = s2 = s3 = s4 = 0.0f; }

    // Returns the 24 dB output, or the 12 dB one when twoPole is set.
    float process (float x, float g, float k, float in, float out, bool twoPole)
    {
        const float h = 1.0f / (1.0f + g);
        const float G = g * h;
        const float G2 = G * G;
        const float S = h * (G2 * G * s1 + G2 * s2 + G * s3 + s4);
        const float feedback = (G2 * G2 * x * in + S) / (1.0f + k * G2 * G2);
        const float u = softTanh (x * in - k * feedback);

        const float y1 = stage (u, G, s1);
        const float y2 = stage (y1, G, s2);
        const float y3 = stage (y2, G, s3);
        const float y4 = stage (y3, G, s4);
        return (twoPole ? y2 : y4) * out;
    }

private:
    static float stage (float x, float G, float& s)
    {
        const float v = (x - s) * G;
        const float y = v + s;
        s = y + v;
        return y;
    }

    float s1 = 0.0f, s2 = 0.0f, s3 = 0.0f, s4 = 0.0f;
};

// Second-order Butterworth high-pass, no resonance.
class HighPass
{
public:
    void reset() { ic1 = ic2 = 0.0f; }

    float process (float x, float g)
    {
        constexpr float k = 1.41421356f;
        const float a1 = 1.0f / (1.0f + g * (g + k));
        const float v3 = x - ic2;
        const float v1 = a1 * (ic1 + g * v3);
        const float v2 = ic2 + g * v1;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        return x - k * v1 - v2;
    }

private:
    float ic1 = 0.0f, ic2 = 0.0f;
};

// First-order filters for the effects.
struct OnePole
{
    float state = 0.0f;

    static float coeff (float cutoff, float sampleRate)
    {
        const float g = std::tan (kPi * std::min (cutoff, sampleRate * 0.45f) / sampleRate);
        return g / (1.0f + g);
    }
    float low (float x, float a)
    {
        const float v = (x - state) * a;
        const float y = v + state;
        state = y + v;
        return y;
    }
    float high (float x, float a) { return x - low (x, a); }
};
} // namespace gs
