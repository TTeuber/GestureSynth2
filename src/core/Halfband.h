#pragma once

#include "Maths.h"

#include <array>

namespace gs
{
// Halves the sample rate with an elliptic half-band filter built from two all-pass
// chains (Valenzuela and Constantinides, 1983). Steep, cheap, and with no latency
// to report, which is what an instrument wants.
class Halfband
{
public:
    static constexpr int kCoeffs = 10;

    explicit Halfband (double transition = 0.028) { design (transition); }

    void reset() { x1.fill (0.0f); y1.fill (0.0f); }

    float decimate (float first, float second)
    {
        float even = second, odd = first;
        for (size_t i = 0; i < kCoeffs; i += 2)
        {
            even = allpass (i, even);
            odd = allpass (i + 1, odd);
        }
        return 0.5f * (even + odd);
    }

private:
    float allpass (size_t i, float x)
    {
        const float y = a[i] * (x - y1[i]) + x1[i];
        x1[i] = x;
        y1[i] = y;
        return y;
    }

    void design (double transition)
    {
        constexpr double pi = 3.14159265358979323846;
        double k = std::tan ((1.0 - transition * 2.0) * pi / 4.0);
        k *= k;
        const double kk = std::pow (1.0 - k * k, 0.25);
        const double e = 0.5 * (1.0 - kk) / (1.0 + kk);
        const double e4 = e * e * e * e;
        const double q = e * (1.0 + e4 * (2.0 + e4 * (15.0 + 150.0 * e4)));
        constexpr int order = kCoeffs * 2 + 1;

        for (int index = 0; index < kCoeffs; ++index)
        {
            const double c = double (index + 1);
            double num = 0.0, den = 0.5;
            for (int i = 0; i < 12; ++i)
                num += (i % 2 == 0 ? 1.0 : -1.0) * std::pow (q, double (i * (i + 1))) * std::sin (double (2 * i + 1) * c * pi / order);
            for (int i = 1; i < 12; ++i)
                den += (i % 2 == 0 ? 1.0 : -1.0) * std::pow (q, double (i * i)) * std::cos (double (2 * i) * c * pi / order);
            const double w = num * std::pow (q, 0.25) / den;
            const double w2 = w * w;
            const double x = std::sqrt ((1.0 - w2 * k) * (1.0 - w2 / k)) / (1.0 + w2);
            a[size_t (index)] = float ((1.0 - x) / (1.0 + x));
        }
    }

    std::array<float, kCoeffs> a {}, x1 {}, y1 {};
};
} // namespace gs
