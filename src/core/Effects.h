#pragma once

#include "Filter.h"
#include "Maths.h"

#include <array>
#include <vector>

namespace gs
{
// A circular buffer read at a fractional distance behind the write position.
class DelayLine
{
public:
    void prepare (int maxSamples)
    {
        int size = 1;
        while (size < maxSamples + 4)
            size <<= 1;
        buffer.assign (size_t (size), 0.0f);
        mask = size - 1;
        pos = 0;
    }
    void clear() { std::fill (buffer.begin(), buffer.end(), 0.0f); }
    void write (float x)
    {
        pos = (pos + 1) & mask;
        buffer[size_t (pos)] = x;
    }
    float at (int delay) const { return buffer[size_t ((pos - delay) & mask)]; }

    float linear (float delay) const
    {
        const int i = int (delay);
        return lerp (at (i), at (i + 1), delay - float (i));
    }
    float cubic (float delay) const // needs delay >= 1
    {
        const int i = int (delay);
        const float t = delay - float (i);
        const float a = at (i - 1), b = at (i), c = at (i + 1), d = at (i + 2);
        return b + 0.5f * t * (c - a + t * (2.0f * a - 5.0f * b + 4.0f * c - d + t * (3.0f * (b - c) + d - a)));
    }
    int maxDelay() const { return mask - 3; }

private:
    std::vector<float> buffer;
    int mask = 0, pos = 0;
};

class Allpass
{
public:
    void prepare (int maxSamples) { line.prepare (maxSamples); }
    void clear() { line.clear(); }
    float process (float x, int delay, float g)
    {
        const float d = line.at (delay - 1);
        const float v = x - g * d;
        line.write (v);
        return d + g * v;
    }

private:
    DelayLine line;
};

// One-pole smoothing of a control value, applied every sample.
struct Smooth
{
    float value = 0.0f, coeff = 1.0f;
    void prepare (float seconds, float sampleRate) { coeff = 1.0f - std::exp (-1.0f / (seconds * sampleRate)); }
    float to (float target) { return value += (target - value) * coeff; }
};

//==============================================================================
// Two bucket-brigade lines swept in opposite directions by one triangle, as in the
// Juno-60. Modes i, ii and i+ii use the hardware's measured rates and delay ranges.
class Chorus
{
public:
    enum Mode { off, one, two, both, free };
    struct Settings
    {
        int mode = off;
        float rate = 0.5f, depth = 0.5f, mix = 0.5f;
    };

    void prepare (float sr)
    {
        sampleRate = sr;
        for (auto& l : lines)
            l.prepare (int (0.02f * sr));
        wet.prepare (0.02f, sr);
        dry.prepare (0.02f, sr);
        centre.prepare (0.05f, sr);
        swing.prepare (0.05f, sr);
        reset();
    }
    void reset()
    {
        for (auto& l : lines) l.clear();
        for (auto& f : tone) f = {};
        phase = 0.0f;
        wet.value = 0.0f;
        dry.value = 1.0f;
        centre.value = 0.0035f;
        swing.value = 0.0f;
    }

    void process (float* left, float* right, int n, const Settings& s)
    {
        if (s.mode == off && wet.value < 1.0e-4f)
        {
            for (int i = 0; i < n; ++i)
                push (0.5f * (left[i] + right[i]));
            return;
        }

        float rate = s.rate, middle = 0.003505f, range = 0.001845f, spread = 1.0f;
        switch (s.mode)
        {
            case one: rate = 0.513f; break;
            case two: rate = 0.863f; break;
            case both: rate = 9.75f; middle = 0.0035f; range = 0.0002f; spread = -1.0f; break;
            case free: middle = 0.001f + 0.0055f * s.depth + 0.0005f; range = 0.0055f * s.depth; break;
            default: break;
        }
        const float angle = clamp01 (s.mix) * kPi * 0.5f;
        const float wetTarget = s.mode == off ? 0.0f : std::sin (angle);
        const float dryTarget = s.mode == off ? 1.0f : std::cos (angle);
        const float inc = rate / sampleRate;
        const float lp = OnePole::coeff (9500.0f, sampleRate);

        for (int i = 0; i < n; ++i)
        {
            push (0.5f * (left[i] + right[i]));
            phase = phase + inc;
            if (phase >= 1.0f) phase -= 1.0f;
            const float tri = 4.0f * std::abs (phase - 0.5f) - 1.0f;
            const float c = centre.to (middle), d = swing.to (range);
            const float w = wet.to (wetTarget), g = dry.to (dryTarget);
            const float l = lines[0].cubic (std::max (1.0f, (c + d * tri) * sampleRate));
            const float r = lines[1].cubic (std::max (1.0f, (c - d * tri * spread) * sampleRate));
            left[i] = left[i] * g + tone[1].low (tone[0].low (l, lp), lp) * w;
            right[i] = right[i] * g + tone[3].low (tone[2].low (r, lp), lp) * w;
        }
    }

private:
    void push (float x)
    {
        lines[0].write (x);
        lines[1].write (x);
    }

    std::array<DelayLine, 2> lines;
    std::array<OnePole, 4> tone;
    Smooth wet, dry, centre, swing;
    float sampleRate = 48000.0f, phase = 0.0f;
};

//==============================================================================
// Stereo echo. Filters and saturation sit inside the loop, so repeats darken and
// soften the way an analogue delay's do; changing the time bends the pitch.
class Delay
{
public:
    struct Settings
    {
        bool on = false, pingPong = false;
        float time = 0.375f, feedback = 0.4f, mix = 0.3f; // seconds
        float highPass = 80.0f, lowPass = 4000.0f, drive = 0.3f, wow = 0.15f, smear = 0.0f;
    };
    static constexpr float kMaxSeconds = 4.0f;

    void prepare (float sr)
    {
        sampleRate = sr;
        for (auto& l : lines)
            l.prepare (int ((kMaxSeconds + 0.05f) * sr));
        for (size_t c = 0; c < 2; ++c)
            for (size_t i = 0; i < 4; ++i)
            {
                smearLength[c][i] = std::max (1, int (kSmear[c][i] * 0.001f * sr));
                smearers[c][i].prepare (smearLength[c][i]);
            }
        time.prepare (0.09f, sr);
        send.prepare (0.01f, sr);
        wet.prepare (0.02f, sr);
        feedback.prepare (0.02f, sr);
        reset();
    }
    void reset()
    {
        for (auto& l : lines) l.clear();
        for (auto& c : smearers) for (auto& a : c) a.clear();
        lowState = {};
        highState = {};
        send.value = wet.value = 0.0f;
        clean = true;
        time.value = -1.0f;
        phase = 0.0f;
    }

    void process (float* left, float* right, int n, const Settings& s)
    {
        if (! s.on && wet.value < 1.0e-5f)
        {
            if (! clean)
                reset();
            return;
        }
        clean = false;

        const float target = std::clamp (s.time, 0.002f, kMaxSeconds) * sampleRate;
        if (time.value < 0.0f)
            time.value = target;
        const float lp = OnePole::coeff (s.lowPass, sampleRate), hp = OnePole::coeff (s.highPass, sampleRate);
        const float gain = 1.0f + 5.0f * s.drive * s.drive, makeup = 1.0f / (1.0f + 1.8f * s.drive * s.drive);
        const float wowDepth = s.wow * s.wow * 0.004f * sampleRate, inc = 0.63f / sampleRate;
        const float g = 0.62f * s.smear;

        for (int i = 0; i < n; ++i)
        {
            const float t = time.to (target);
            const float f = feedback.to (s.feedback * 0.98f);
            phase += inc;
            if (phase >= 1.0f) phase -= 1.0f;
            const float wowL = parabola (phase), wowR = parabola (wrapped (phase + 0.31f));
            float l = lines[0].cubic (std::max (1.0f, t + wowDepth * (1.0f + wowL)));
            float r = lines[1].cubic (std::max (1.0f, t + wowDepth * (1.0f + wowR)));
            l = highState[0].high (lowState[0].low (l, lp), hp);
            r = highState[1].high (lowState[1].low (r, lp), hp);
            l = softTanh (l * gain) * makeup;
            r = softTanh (r * gain) * makeup;

            const float in = send.to (s.on ? 1.0f : 0.0f);
            float inL = left[i] * in, inR = right[i] * in;
            if (g > 0.001f)
                for (size_t a = 0; a < 4; ++a)
                {
                    inL = smearers[0][a].process (inL, smearLength[0][a], g);
                    inR = smearers[1][a].process (inR, smearLength[1][a], g);
                }

            if (s.pingPong)
            {
                lines[0].write (0.5f * (inL + inR) + r * f);
                lines[1].write (l * f);
            }
            else
            {
                lines[0].write (inL + l * f);
                lines[1].write (inR + r * f);
            }

            const float w = wet.to (s.on ? s.mix * 1.2f : 0.0f);
            left[i] += l * w;
            right[i] += r * w;
        }
    }

private:
    static float wrapped (float p) { return p >= 1.0f ? p - 1.0f : p; }
    static float parabola (float p) // a cheap sine
    {
        const float x = p * 2.0f - 1.0f;
        return 4.0f * x * (1.0f - std::abs (x));
    }
    static constexpr float kSmear[2][4] { { 4.7f, 7.9f, 13.1f, 21.7f }, { 5.3f, 8.9f, 12.1f, 23.3f } };

    std::array<DelayLine, 2> lines;
    std::array<std::array<Allpass, 4>, 2> smearers;
    std::array<std::array<int, 4>, 2> smearLength {};
    std::array<OnePole, 2> lowState {}, highState {};
    Smooth time, send, wet, feedback;
    float sampleRate = 48000.0f, phase = 0.0f;
    bool clean = true;
};

//==============================================================================
// Sixteen delay lines feeding back through a Hadamard matrix. Bass and treble decay
// at their own rates, and the lines drift slightly so the tail never rings.
class Reverb
{
public:
    struct Settings
    {
        bool on = false;
        float decay = 3.0f, size = 0.5f, mix = 0.3f, damp = 6000.0f, bass = 0.6f, pre = 0.02f, width = 1.0f, wow = 0.3f;
    };
    static constexpr int kLines = 16;

    void prepare (float sr)
    {
        sampleRate = sr;
        for (auto& l : lines)
            l.prepare (int (0.19f * sr));
        for (auto& p : pre)
            p.prepare (int (0.32f * sr));
        for (size_t c = 0; c < 2; ++c)
            for (size_t i = 0; i < 4; ++i)
            {
                diffuseLength[c][i] = std::max (1, int (kDiffuse[c][i] * 0.001f * sr));
                diffusers[c][i].prepare (diffuseLength[c][i]);
            }
        send.prepare (0.02f, sr);
        wet.prepare (0.03f, sr);
        size.prepare (0.25f, sr);
        preTime.prepare (0.1f, sr);
        reset();
    }
    void reset()
    {
        for (auto& l : lines) l.clear();
        for (auto& p : pre) p.clear();
        for (auto& c : diffusers) for (auto& a : c) a.clear();
        dampState.fill (0.0f);
        bassState.fill (0.0f);
        for (size_t i = 0; i < kLines; ++i)
            drift[i] = float (i) / float (kLines);
        send.value = wet.value = 0.0f;
        size.value = -1.0f;
        clean = true;
    }

    void process (float* left, float* right, int n, const Settings& s)
    {
        if (! s.on && wet.value < 1.0e-5f)
        {
            if (! clean)
                reset();
            return;
        }
        clean = false;

        const float scale = 0.35f + 1.35f * s.size;
        if (size.value < 0.0f)
        {
            size.value = scale;
            preTime.value = s.pre * sampleRate;
        }

        const float damp = 1.0f - std::exp (-kTwoPi * std::min (s.damp, sampleRate * 0.45f) / sampleRate);
        const float bassCoeff = 1.0f - std::exp (-kTwoPi * 260.0f / sampleRate);
        const float bassDecay = s.decay * (0.4f + s.bass); // 0.6 leaves the bass alone
        std::array<float, kLines> gain, bassGain;
        for (size_t i = 0; i < kLines; ++i)
        {
            const float seconds = kLengths[i] * 0.001f * scale;
            gain[i] = std::pow (10.0f, -3.0f * seconds / s.decay);
            bassGain[i] = std::pow (10.0f, -3.0f * seconds / bassDecay) - gain[i];
        }
        const float driftDepth = s.wow * 0.0006f * sampleRate;
        const float driftInc = (0.25f + 0.9f * s.wow) / sampleRate;

        for (int i = 0; i < n; ++i)
        {
            const float in = send.to (s.on ? 0.32f : 0.0f);
            pre[0].write (left[i] * in);
            pre[1].write (right[i] * in);
            const float p = preTime.to (s.pre * sampleRate);
            float inL = pre[0].linear (p), inR = pre[1].linear (p);
            for (size_t a = 0; a < 4; ++a)
            {
                inL = diffusers[0][a].process (inL, diffuseLength[0][a], 0.68f);
                inR = diffusers[1][a].process (inR, diffuseLength[1][a], 0.68f);
            }

            const float sz = size.to (scale) * 0.001f * sampleRate;
            std::array<float, kLines> x;
            for (size_t l = 0; l < kLines; ++l)
            {
                drift[l] += driftInc * kDriftRate[l & 3];
                if (drift[l] >= 1.0f) drift[l] -= 1.0f;
                const float tri = std::abs (drift[l] * 2.0f - 1.0f);
                const float v = lines[l].linear (kLengths[l] * sz + driftDepth * tri);
                dampState[l] += (v - dampState[l]) * damp;
                bassState[l] += (dampState[l] - bassState[l]) * bassCoeff;
                x[l] = dampState[l] * gain[l] + bassState[l] * bassGain[l];
            }

            float outL = 0.0f, outR = 0.0f;
            for (size_t l = 0; l < kLines; l += 4)
            {
                outL += x[l] - x[l + 1] + x[l + 2] * 0.5f - x[l + 3] * 0.5f;
                outR += x[l + 1] * 0.5f - x[l + 2] + x[l + 3] - x[l] * 0.5f;
            }

            for (size_t half = 1; half < kLines; half <<= 1)
                for (size_t a = 0; a < kLines; a += half << 1)
                    for (size_t b = a; b < a + half; ++b)
                    {
                        const float u = x[b], v = x[b + half];
                        x[b] = u + v;
                        x[b + half] = u - v;
                    }
            for (size_t l = 0; l < kLines; ++l)
                lines[l].write (x[l] * 0.25f + ((l & 1) ? inR : inL) * ((l & 2) ? -1.0f : 1.0f));

            const float mid = 0.5f * (outL + outR), side = 0.5f * (outL - outR) * s.width;
            const float w = wet.to (s.on ? s.mix : 0.0f);
            const float dry = 1.0f - 0.45f * w;
            left[i] = left[i] * dry + (mid + side) * w * 1.5f;
            right[i] = right[i] * dry + (mid - side) * w * 1.5f;
        }
    }

private:
    // Milliseconds at a size of 1, spread so no two share a common ratio.
    static constexpr float kLengths[kLines] { 31.71f, 37.11f, 40.23f, 44.14f, 47.72f, 51.18f, 55.71f, 59.35f,
                                              63.97f, 68.04f, 71.99f, 76.43f, 81.02f, 86.21f, 91.07f, 97.33f };
    static constexpr float kDiffuse[2][4] { { 4.77f, 3.59f, 12.73f, 9.30f }, { 5.03f, 3.31f, 12.11f, 9.83f } };
    static constexpr float kDriftRate[4] { 1.0f, 1.31f, 0.83f, 1.13f };

    std::array<DelayLine, kLines> lines;
    std::array<DelayLine, 2> pre;
    std::array<std::array<Allpass, 4>, 2> diffusers;
    std::array<std::array<int, 4>, 2> diffuseLength {};
    std::array<float, kLines> dampState {}, bassState {}, drift {};
    Smooth send, wet, size, preTime;
    float sampleRate = 48000.0f;
    bool clean = true;
};

// Transparent below about -3 dBFS, then bends towards full scale and never exceeds it.
inline float limitSoftly (float x)
{
    constexpr float knee = 0.7f;
    const float a = std::abs (x);
    if (a <= knee)
        return x;
    const float over = (a - knee) / (1.0f - knee);
    const float y = knee + (1.0f - knee) * (over / (1.0f + over));
    return x < 0.0f ? -y : y;
}
} // namespace gs
