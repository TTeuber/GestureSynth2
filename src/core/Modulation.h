#pragma once

#include "Maths.h"
#include "Params.h"

namespace gs
{
// Everything that can be dragged onto a control.
enum class Src : uint8_t
{
    lfo1, lfo2, lfo3, lfo4,
    env1, env2, env3, env4,
    macro1, macro2, macro3, macro4,
    velocity, key, wheel, bend, pressure, slide, expression, random,
    count
};

inline constexpr int kNumSources = int (Src::count);

struct SourceDef
{
    std::string_view id, label;
    bool bipolar;  // natural range is -1..1 rather than 0..1
    bool perVoice; // differs between voices
};

inline constexpr std::array<SourceDef, size_t (kNumSources)> kSources { {
    { "lfo1", "lfo 1", true, true }, { "lfo2", "lfo 2", true, true }, { "lfo3", "lfo 3", true, true }, { "lfo4", "lfo 4", true, true },
    { "env1", "env 1", false, true }, { "env2", "env 2", false, true }, { "env3", "env 3", false, true }, { "env4", "env 4", false, true },
    { "macro1", "macro 1", false, false }, { "macro2", "macro 2", false, false }, { "macro3", "macro 3", false, false }, { "macro4", "macro 4", false, false },
    { "velocity", "vel", false, true }, { "key", "key", true, true }, { "wheel", "wheel", false, false }, { "bend", "bend", true, true },
    { "pressure", "press", false, true }, { "slide", "slide", false, true }, { "expression", "expr", false, false }, { "random", "rand", true, true },
} };

inline int findSource (std::string_view id)
{
    for (int i = 0; i < kNumSources; ++i)
        if (kSources[size_t (i)].id == id)
            return i;
    return -1;
}

struct Route
{
    int source = -1; // Src, or -1 for an empty slot
    int dest = -1;   // P
    float depth = 0.0f;
    bool bipolar = false; // send the source as -1..1 instead of 0..1
    bool bypassed = false;

    bool operator== (const Route&) const = default;
    bool isActive() const { return source >= 0 && dest >= 0 && ! bypassed && depth != 0.0f; }
};

inline constexpr int kNumRoutes = 18;
using Routes = std::array<Route, size_t (kNumRoutes)>;

// The amount a route adds to its destination, in the destination's 0..1 space.
// Mirrored by routeOffset() in ui/src/maths.ts.
inline float routeOffset (const Route& r, float sourceValue)
{
    const bool natural = kSources[size_t (r.source)].bipolar;
    float v = sourceValue;
    if (natural && ! r.bipolar)
        v = v * 0.5f + 0.5f;
    else if (! natural && r.bipolar)
        v = v * 2.0f - 1.0f;
    const float depth = kParams[size_t (r.dest)].squaredDepth ? r.depth * std::abs (r.depth) : r.depth;
    return v * depth;
}
} // namespace gs
