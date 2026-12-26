#pragma once

// A minimal host for the engine: parameters in plain atomics, fixed-size blocks.

#include "engine/Engine.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

namespace gs2::test
{
    constexpr double kRate = 48000.0;
    constexpr int kBlock = 256;

    struct Rig
    {
        std::array<std::atomic<float>, kNumParams> values {};
        Engine engine;
        std::vector<float> left, right;
        Transport transport;

        Rig()
        {
            ParamSources sources {};
            for (int p = 0; p < kNumParams; ++p)
            {
                values[static_cast<size_t> (p)].store (paramSpecs()[static_cast<size_t> (p)].def);
                sources[static_cast<size_t> (p)] = &values[static_cast<size_t> (p)];
            }
            engine.setParameterSources (sources);
            engine.prepare (kRate, kBlock);
            set (P::Drift, 0.0f);
        }

        void set (P p, float plain) { values[static_cast<size_t> (idx (p))].store (plain); }

        // Renders `seconds` of audio, appending to left/right
        void run (double seconds)
        {
            const int total = static_cast<int> (seconds * kRate);
            std::vector<float> l (kBlock), r (kBlock);
            for (int done = 0; done < total; done += kBlock)
            {
                const int n = std::min (kBlock, total - done);
                engine.beginBlock (transport, n);
                engine.render (l.data(), r.data(), n);
                engine.endBlock();
                left.insert (left.end(), l.begin(), l.begin() + n);
                right.insert (right.end(), r.begin(), r.begin() + n);
                if (transport.hostPlaying)
                    transport.ppqAtBlockStart += static_cast<double> (n) / kRate * transport.bpm / 60.0;
            }
        }

        void clear()
        {
            left.clear();
            right.clear();
        }

        const Telemetry& telemetry()
        {
            engine.telemetryOutput().fetch();
            return engine.telemetryOutput().readBuffer();
        }

        void route (Src s, P dest, float depth, bool bipolar = true)
        {
            auto& t = engine.routingInput().writeBuffer();
            t.routings[static_cast<size_t> (t.count)] = { s, dest, depth, bipolar, false };
            t.count++;
            t.rebuildIndex();
            engine.routingInput().publish();
            // Keep the next write buffer in step so further routes accumulate
            engine.routingInput().writeBuffer() = t;
        }
    };

    inline float rms (const std::vector<float>& x, size_t from = 0, size_t to = SIZE_MAX)
    {
        to = std::min (to, x.size());
        double sum = 0.0;
        for (size_t i = from; i < to; ++i)
            sum += static_cast<double> (x[i]) * static_cast<double> (x[i]);
        return to > from ? static_cast<float> (std::sqrt (sum / static_cast<double> (to - from))) : 0.0f;
    }

    // Fundamental estimate from rising zero crossings
    inline float estimateHz (const std::vector<float>& x, size_t from, size_t to)
    {
        int first = -1, last = -1, count = 0;
        for (size_t i = from + 1; i < to; ++i)
            if (x[i - 1] < 0.0f && x[i] >= 0.0f)
            {
                if (first < 0)
                    first = static_cast<int> (i);
                last = static_cast<int> (i);
                ++count;
            }
        if (count < 2)
            return 0.0f;
        return static_cast<float> (count - 1) * static_cast<float> (kRate) / static_cast<float> (last - first);
    }

    inline bool allFinite (const std::vector<float>& x)
    {
        for (float v : x)
            if (! std::isfinite (v))
                return false;
        return true;
    }
} // namespace gs2::test
