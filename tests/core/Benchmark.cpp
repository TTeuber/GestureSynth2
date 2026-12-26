// Prints how much of one CPU core the engine needs. Run a Release build.

#include "Helpers.h"

#include <chrono>
#include <cstdio>

using namespace gs;
using namespace gs::test;

static void measure (const char* name, const Rig& setup, int notes)
{
    Rig rig;
    rig.params = setup.params;
    rig.mod = setup.mod;
    for (int i = 0; i < notes; ++i)
        rig.note (36 + i * 4);
    rig.run (4800);
    rig.left.reserve (2000000);
    rig.right.reserve (2000000);
    const auto start = std::chrono::steady_clock::now();
    constexpr int seconds = 10;
    rig.run (48000 * seconds, 128);
    const std::chrono::duration<double> took = std::chrono::steady_clock::now() - start;
    std::printf ("%-46s %5.1f %%\n", name, took.count() / seconds * 100.0);
}

int main()
{
    const auto held = [] { Rig r; r.set (P::env1_s, 1.0f).set (P::voice_count, 16); return r; };
    measure ("idle", held(), 0);
    measure ("8 voices, saw", held(), 8);
    {
        auto r = held();
        r.set (P::osc_pulse, 1.0f).set (P::osc_sub, 1.0f).set (P::osc_noise, 0.5f);
        r.route (0, Src::lfo1, P::osc_pw, 0.3f, true).route (1, Src::env2, P::lp_cut, 0.3f);
        r.set (P::cho_mode, 1).set (P::dly_on, 1).set (P::rev_on, 1);
        measure ("8 voices, everything on, all effects", r, 8);
        measure ("16 voices, everything on, all effects", r, 16);
        r.set (P::uni_count, 4);
        measure ("16 voices, stack of 4, all effects", r, 16);
        r.set (P::uni_count, 8);
        measure ("16 voices, stack of 8, all effects", r, 16);
    }
}
