#pragma once

#include "core/Engine.h"

#include <complex>
#include <memory>
#include <vector>

namespace gs::test
{
// Magnitudes of a Hann-windowed DFT, normalised so a full-scale sine reads 1.
inline std::vector<float> spectrum (const std::vector<float>& x)
{
    const size_t n = x.size(); // power of two
    std::vector<std::complex<double>> a (n);
    for (size_t i = 0; i < n; ++i)
        a[i] = double (x[i]) * (0.5 - 0.5 * std::cos (2.0 * 3.141592653589793 * double (i) / double (n)));
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const std::complex<double> w = std::polar (1.0, -2.0 * 3.141592653589793 / double (len));
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<double> z = 1.0;
            for (size_t k = 0; k < len / 2; ++k, z *= w)
            {
                const auto u = a[i + k], v = a[i + k + len / 2] * z;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
            }
        }
    }
    std::vector<float> m (n / 2);
    for (size_t i = 0; i < n / 2; ++i)
        m[i] = float (std::abs (a[i]) * 4.0 / double (n));
    return m;
}

inline float db (float x) { return 20.0f * std::log10 (std::max (x, 1.0e-12f)); }

inline float rms (const std::vector<float>& x, size_t from = 0, size_t to = 0)
{
    to = to == 0 ? x.size() : to;
    double s = 0.0;
    for (size_t i = from; i < to; ++i)
        s += double (x[i]) * double (x[i]);
    return float (std::sqrt (s / double (to - from)));
}

inline float peak (const std::vector<float>& x)
{
    float p = 0.0f;
    for (auto v : x)
        p = std::max (p, std::abs (v));
    return p;
}

// Frequency of the lowest strong partial, refined by interpolation.
inline float findPitch (const std::vector<float>& x, float sampleRate)
{
    const auto m = spectrum (x);
    const float top = *std::max_element (m.begin(), m.end());
    for (size_t i = 2; i + 1 < m.size(); ++i)
        if (m[i] > top * 0.3f && m[i] >= m[i - 1] && m[i] >= m[i + 1])
        {
            const float a = std::log (m[i - 1]), b = std::log (m[i]), c = std::log (m[i + 1]);
            return (float (i) + 0.5f * (a - c) / (a - 2.0f * b + c)) * sampleRate / float (x.size());
        }
    return 0.0f;
}

// An engine with parameters set by real value, rendering to vectors.
struct Rig
{
    explicit Rig (double sr = 48000.0) : sampleRate (sr)
    {
        for (int i = 0; i < kNumParams; ++i)
            params[size_t (i)] = kParams[size_t (i)].toNorm (kParams[size_t (i)].def);
        set (P::amp_vel, 0.0f);
        engine->prepare (sr);
    }

    Rig& set (P p, float value)
    {
        params[size_t (idx (p))] = def (p).toNorm (value);
        return *this;
    }

    Rig& route (int slot, Src s, P dest, float depth, bool bipolar = false)
    {
        mod.routes[size_t (slot)] = { int (s), idx (dest), depth, bipolar, false };
        return *this;
    }

    void note (int n, float velocity = 1.0f, int channel = 0, int offset = 0)
    {
        engine->push ({ offset, Event::noteOn, uint8_t (channel), uint8_t (n), velocity });
    }
    void off (int n, int channel = 0, int offset = 0) { engine->push ({ offset, Event::noteOff, uint8_t (channel), uint8_t (n), 0.0f }); }
    void send (Event::Type t, float v, int channel = 0, int n = 0) { engine->push ({ 0, t, uint8_t (channel), uint8_t (n), v }); }

    // Appends to left and right.
    void run (int samples, int block = 256)
    {
        engine->setParams (params);
        engine->setMod (mod);
        std::vector<float> l (static_cast<size_t> (block)), r (static_cast<size_t> (block));
        while (samples > 0)
        {
            const int n = std::min (samples, block);
            engine->process (l.data(), r.data(), n, transport);
            if (transport.playing)
                transport.beats += transport.bpm / 60.0 / sampleRate * n;
            left.insert (left.end(), l.begin(), l.begin() + n);
            right.insert (right.end(), r.begin(), r.begin() + n);
            samples -= n;
        }
    }

    std::vector<float> last (size_t n) const { return { left.end() - long (n), left.end() }; }

    double sampleRate;
    std::unique_ptr<Engine> engine = std::make_unique<Engine>();
    ParamValues params {};
    ModSetup mod = [] { ModSetup m; for (auto& t : m.tables) t.render (LfoShape::sine()); return m; }();
    Transport transport;
    std::vector<float> left, right;
};
} // namespace gs::test
