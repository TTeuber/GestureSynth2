#pragma once

// Modulation sources and the routing table that connects them to parameters.

#include "Params.h"

#include <array>
#include <cstdint>
#include <string_view>

namespace gs2
{
    enum class Src : uint8_t
    {
        Env1, Env2, Env3, Env4,
        Lfo1, Lfo2, Lfo3, Lfo4,
        Velocity,
        Key,
        Random,     // per-note random value
        Pressure,   // poly aftertouch / MPE pressure / channel aftertouch
        Slide,      // MPE slide (CC74)
        ModWheel,
        PitchBend,
        Expression, // CC11
        Macro1, Macro2, Macro3, Macro4,
        Count
    };

    inline constexpr int kNumSources = static_cast<int> (Src::Count);

    struct SourceInfo
    {
        Src id;
        const char* key;
        const char* label;
        bool bipolar;   // natural polarity of the raw signal
        bool perVoice;  // false = one value for the whole synth
    };

    inline constexpr std::array<SourceInfo, kNumSources> kSources { {
        { Src::Env1, "env1", "env 1", false, true },
        { Src::Env2, "env2", "env 2", false, true },
        { Src::Env3, "env3", "env 3", false, true },
        { Src::Env4, "env4", "env 4", false, true },
        { Src::Lfo1, "lfo1", "lfo 1", true, true },
        { Src::Lfo2, "lfo2", "lfo 2", true, true },
        { Src::Lfo3, "lfo3", "lfo 3", true, true },
        { Src::Lfo4, "lfo4", "lfo 4", true, true },
        { Src::Velocity, "velocity", "vel", false, true },
        { Src::Key, "key", "key", true, true },
        { Src::Random, "random", "rand", true, true },
        { Src::Pressure, "pressure", "press", false, true },
        { Src::Slide, "slide", "slide", false, true },
        { Src::ModWheel, "modwheel", "mw", false, false },
        { Src::PitchBend, "pitchbend", "pb", true, false },
        { Src::Expression, "expression", "exp", false, false },
        { Src::Macro1, "macro1", "m1", false, false },
        { Src::Macro2, "macro2", "m2", false, false },
        { Src::Macro3, "macro3", "m3", false, false },
        { Src::Macro4, "macro4", "m4", false, false },
    } };

    constexpr int idx (Src s) noexcept { return static_cast<int> (s); }
    constexpr const SourceInfo& sourceInfo (Src s) noexcept { return kSources[static_cast<size_t> (s)]; }

    inline Src sourceFromKey (std::string_view key) noexcept
    {
        for (const auto& s : kSources)
            if (key == s.key)
                return s.id;
        return Src::Count;
    }

    // One source -> destination connection. Depth is in normalised parameter
    // units: +1 sweeps the whole range of the destination.
    struct Routing
    {
        Src source = Src::Count;
        P dest = P::Count;
        float depth = 0.0f;
        bool bipolar = false;
        bool bypassed = false;
    };

    inline constexpr int kMaxRoutings = 64;

    struct RoutingTable
    {
        std::array<Routing, kMaxRoutings> routings {};
        int count = 0;

        // Which destinations are touched by at least one active routing, so the
        // engine only recomputes what is actually modulated.
        std::array<uint16_t, kNumParams> modulatedDests {};
        int numModulatedDests = 0;

        void rebuildIndex() noexcept
        {
            std::array<bool, kNumParams> touched {};
            for (int i = 0; i < count; ++i)
            {
                const auto& r = routings[static_cast<size_t> (i)];
                if (! r.bypassed && r.dest != P::Count && r.source != Src::Count)
                    touched[static_cast<size_t> (r.dest)] = true;
            }
            numModulatedDests = 0;
            for (int p = 0; p < kNumParams; ++p)
                if (touched[static_cast<size_t> (p)])
                    modulatedDests[static_cast<size_t> (numModulatedDests++)] = static_cast<uint16_t> (p);
        }
    };

    // Raw source value -> value used by a routing with the given polarity
    inline float polarise (float raw, bool sourceIsBipolar, bool routingIsBipolar) noexcept
    {
        if (sourceIsBipolar == routingIsBipolar)
            return raw;
        return routingIsBipolar ? raw * 2.0f - 1.0f : (raw + 1.0f) * 0.5f;
    }
} // namespace gs2
