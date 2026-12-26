#pragma once

// Drawable LFO shapes. A shape is a list of points (x in [0,1], y in [-1,1])
// joined by bent segments; it is rendered into a lookup table for the audio
// thread. The web UI draws shapes with the exact same formula (see bendCurve).

#include "../dsp/Math.h"
#include "Params.h"

#include <array>
#include <cstdio>
#include <string>
#include <vector>

namespace gs2
{
    struct LfoPoint
    {
        float x = 0.0f;
        float y = 0.0f;
        float curve = 0.0f; // bend of the segment that starts at this point
    };

    using LfoShape = std::vector<LfoPoint>;

    inline constexpr int kLfoTableSize = 2048;

    struct LfoTables
    {
        std::array<std::array<float, kLfoTableSize + 1>, kNumLfos> tables {}; // +1 guard point for interpolation
    };

    namespace lfoshapes
    {
        inline LfoShape sine()
        {
            return { { 0.0f, 0.0f, 0.45f }, { 0.25f, 1.0f, -0.45f }, { 0.5f, 0.0f, 0.45f }, { 0.75f, -1.0f, -0.45f }, { 1.0f, 0.0f, 0.0f } };
        }
        inline LfoShape triangle()
        {
            return { { 0.0f, 0.0f, 0.0f }, { 0.25f, 1.0f, 0.0f }, { 0.75f, -1.0f, 0.0f }, { 1.0f, 0.0f, 0.0f } };
        }
        inline LfoShape sawDown()
        {
            return { { 0.0f, 1.0f, 0.0f }, { 1.0f, -1.0f, 0.0f } };
        }
        inline LfoShape square()
        {
            return { { 0.0f, 1.0f, 0.0f }, { 0.5f, 1.0f, 0.0f }, { 0.5f, -1.0f, 0.0f }, { 1.0f, -1.0f, 0.0f } };
        }
        inline LfoShape defaultFor (int lfo)
        {
            switch (lfo)
            {
                case 0: return sine();
                case 1: return triangle();
                case 2: return square();
                default: return sawDown();
            }
        }
    } // namespace lfoshapes

    // Evaluate a shape at phase x in [0,1]
    inline float evaluateShape (const LfoShape& shape, float x) noexcept
    {
        if (shape.empty())
            return 0.0f;
        if (x <= shape.front().x)
            return shape.front().y;
        for (size_t i = 0; i + 1 < shape.size(); ++i)
        {
            const auto& a = shape[i];
            const auto& b = shape[i + 1];
            if (x >= a.x && x < b.x)
            {
                const float t = (x - a.x) / (b.x - a.x);
                return a.y + (b.y - a.y) * dsp::bendCurve (t, a.curve);
            }
        }
        return shape.back().y;
    }

    inline void renderShape (const LfoShape& shape, std::array<float, kLfoTableSize + 1>& table) noexcept
    {
        for (int i = 0; i <= kLfoTableSize; ++i)
        {
            const float x = static_cast<float> (i) / static_cast<float> (kLfoTableSize);
            table[static_cast<size_t> (i)] = std::clamp (evaluateShape (shape, std::min (x, 0.999999f)), -1.0f, 1.0f);
        }
    }

    // "x,y,c;x,y,c;..." <-> shape. Invalid input yields an empty shape.
    inline std::string shapeToString (const LfoShape& shape)
    {
        std::string s;
        char buf[64];
        for (const auto& p : shape)
        {
            std::snprintf (buf, sizeof (buf), "%.5g,%.5g,%.5g;", static_cast<double> (p.x), static_cast<double> (p.y), static_cast<double> (p.curve));
            s += buf;
        }
        return s;
    }

    inline LfoShape shapeFromString (const std::string& s)
    {
        LfoShape shape;
        size_t pos = 0;
        while (pos < s.size() && shape.size() < 128)
        {
            const auto end = s.find (';', pos);
            const auto item = s.substr (pos, end == std::string::npos ? std::string::npos : end - pos);
            float x = 0, y = 0, c = 0;
            if (std::sscanf (item.c_str(), "%f,%f,%f", &x, &y, &c) == 3)
                shape.push_back ({ std::clamp (x, 0.0f, 1.0f), std::clamp (y, -1.0f, 1.0f), std::clamp (c, -1.0f, 1.0f) });
            if (end == std::string::npos)
                break;
            pos = end + 1;
        }
        // Points must be sorted by x and span the whole cycle
        if (shape.size() < 2)
            return {};
        for (size_t i = 1; i < shape.size(); ++i)
            if (shape[i].x < shape[i - 1].x)
                return {};
        shape.front().x = 0.0f;
        shape.back().x = 1.0f;
        return shape;
    }
} // namespace gs2
