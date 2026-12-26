#pragma once

// The one and only parameter table.
//
// Everything reads from here: the host-facing parameters, the engine, the preset
// files and the UI. To add a parameter, add one line to GS_PARAMS, use it in the
// engine, and place it in ui/src/layout.ts. Never rename an id once released:
// ids are what presets and DAW projects are stored under.

#include <array>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace gs
{
enum class Kind : uint8_t
{
    linear,  // min + (max - min) * n
    log,     // min * (max / min) ^ n, for frequencies and rates
    power,   // min + (max - min) * n ^ shape, for times that need to reach zero
    integer,
    choice,
    toggle
};

// Tells the host text and the UI how to print a value.
enum class Unit : uint8_t
{
    none,
    percent,   // 0..1 shown as 0..100
    bipolar,   // -1..1 shown as -100..100
    hertz,
    seconds,
    semitones,
    beats      // bpm
};

// Whether, and where, a parameter can be modulated.
enum class Dest : uint8_t
{
    none,
    voice,  // evaluated separately for every voice
    global  // evaluated once, using the most recent voice for per-voice sources
};

struct Choices
{
    const std::string_view* names = nullptr;
    int count = 0;
};

struct ParamDef
{
    std::string_view id {};
    std::string_view label {}; // short name drawn in the UI
    std::string_view name {};  // full name shown by hosts
    Kind kind = Kind::linear;
    Unit unit = Unit::none;
    Dest dest = Dest::none;
    float min = 0.0f, max = 1.0f, def = 0.0f, shape = 1.0f;
    bool squaredDepth = false; // modulation depth is squared, for fine control of pitch
    Choices choices {};

    constexpr ParamDef voice() const   { auto p = *this; p.dest = Dest::voice; return p; }
    constexpr ParamDef global() const  { auto p = *this; p.dest = Dest::global; return p; }
    constexpr ParamDef squared() const { auto p = *this; p.squaredDepth = true; return p; }
    constexpr ParamDef called (std::string_view i, std::string_view l, std::string_view n) const
    {
        auto p = *this;
        p.id = i;
        p.label = l;
        p.name = n;
        return p;
    }

    constexpr bool isDiscrete() const { return kind == Kind::integer || kind == Kind::choice || kind == Kind::toggle; }

    // Between the 0..1 hosts use and real units. Float in the engine; files use double,
    // because float cannot tell very short times apart well enough to come back the same.
    template <typename T>
    T fromNorm (T n) const
    {
        const T lo = T (min), hi = T (max);
        n = n < T (0) ? T (0) : (n > T (1) ? T (1) : n);
        switch (kind)
        {
            case Kind::linear:  return lo + (hi - lo) * n;
            case Kind::log:     return lo * std::pow (hi / lo, n);
            case Kind::power:   return lo + (hi - lo) * std::pow (n, T (shape));
            case Kind::integer:
            case Kind::choice:  return std::round (lo + (hi - lo) * n);
            case Kind::toggle:  return n >= T (0.5) ? T (1) : T (0);
        }
        return lo;
    }

    template <typename T>
    T toNorm (T v) const
    {
        const T lo = T (min), hi = T (max);
        v = v < lo ? lo : (v > hi ? hi : v);
        switch (kind)
        {
            case Kind::log:   return std::log (v / lo) / std::log (hi / lo);
            case Kind::power: return std::pow ((v - lo) / (hi - lo), T (1) / T (shape));
            case Kind::linear:
            case Kind::integer:
            case Kind::choice:
            case Kind::toggle: break;
        }
        return (v - lo) / (hi - lo);
    }
};

//==============================================================================
// Choice lists

template <size_t N>
constexpr Choices list (const std::array<std::string_view, N>& a) { return { a.data(), int (N) }; }

using Names = std::string_view;

inline constexpr std::array<Names, 4> kRanges { "16", "8", "4", "2" };
inline constexpr std::array<Names, 2> kSlopes { "12", "24" };
inline constexpr std::array<Names, 3> kVoiceModes { "poly", "mono", "legato" };
inline constexpr std::array<Names, 5> kChorusModes { "off", "i", "ii", "i+ii", "free" };
inline constexpr std::array<Names, 3> kLfoModes { "shape", "s+h", "drift" };
inline constexpr std::array<Names, 3> kLfoTriggers { "free", "note", "song" };
inline constexpr std::array<Names, 7> kArpModes { "up", "down", "bounce", "dip", "played", "random", "chord" };

// Ordered slow to fast so a sweep of the control always speeds up.
inline constexpr std::array<Names, 16> kDivisions { "4/1", "2/1", "1/1", "1/2d", "1/2", "1/4d", "1/2t", "1/4",
                                                    "1/8d", "1/4t", "1/8", "1/16d", "1/8t", "1/16", "1/16t", "1/32" };
inline constexpr std::array<float, 16> kDivisionBeats { 16.0f, 8.0f, 4.0f, 3.0f, 2.0f, 1.5f, 4.0f / 3.0f, 1.0f,
                                                        0.75f, 2.0f / 3.0f, 0.5f, 0.375f, 1.0f / 3.0f, 0.25f, 1.0f / 6.0f, 0.125f };

//==============================================================================
// Builders, so the table below reads as one line per parameter

constexpr ParamDef amount (float def)  { ParamDef p; p.unit = Unit::percent; p.def = def; return p; }
constexpr ParamDef bipolar (float def) { ParamDef p; p.unit = Unit::bipolar; p.min = -1.0f; p.def = def; return p; }
constexpr ParamDef lin (float lo, float hi, float def, Unit u) { ParamDef p; p.min = lo; p.max = hi; p.def = def; p.unit = u; return p; }
constexpr ParamDef freq (float lo, float hi, float def) { ParamDef p; p.kind = Kind::log; p.min = lo; p.max = hi; p.def = def; p.unit = Unit::hertz; return p; }
constexpr ParamDef time (float lo, float hi, float def, float shape = 4.0f)
{
    ParamDef p; p.kind = Kind::power; p.min = lo; p.max = hi; p.def = def; p.shape = shape; p.unit = Unit::seconds; return p;
}
constexpr ParamDef logTime (float lo, float hi, float def) { auto p = freq (lo, hi, def); p.unit = Unit::seconds; return p; }
constexpr ParamDef integer (int lo, int hi, int def, Unit u = Unit::none)
{
    ParamDef p; p.kind = Kind::integer; p.min = float (lo); p.max = float (hi); p.def = float (def); p.unit = u; return p;
}
constexpr ParamDef toggle (bool def) { ParamDef p; p.kind = Kind::toggle; p.def = def ? 1.0f : 0.0f; return p; }
constexpr ParamDef choice (Choices c, int def)
{
    ParamDef p; p.kind = Kind::choice; p.choices = c; p.max = float (c.count - 1); p.def = float (def); return p;
}

//==============================================================================
// X (id, short label, host name, definition)

#define GS_ENV_PARAMS(X, n, a, d, s, r) \
    X (env##n##_a,  "atk", "Env " #n " Attack",        time (0.001f, 10.0f, a)) \
    X (env##n##_d,  "dec", "Env " #n " Decay",         time (0.001f, 10.0f, d)) \
    X (env##n##_s,  "sus", "Env " #n " Sustain",       amount (s)) \
    X (env##n##_r,  "rel", "Env " #n " Release",       time (0.001f, 10.0f, r)) \
    X (env##n##_ac, "atk curve", "Env " #n " Attack Curve",  bipolar (0.3f)) \
    X (env##n##_dc, "dec curve", "Env " #n " Decay Curve",   bipolar (0.6f)) \
    X (env##n##_rc, "rel curve", "Env " #n " Release Curve", bipolar (0.6f))

#define GS_LFO_PARAMS(X, n, r) \
    X (lfo##n##_rate,  "rate",  "LFO " #n " Rate",       freq (0.02f, 40.0f, r)) \
    X (lfo##n##_sync,  "sync",  "LFO " #n " Sync",       toggle (false)) \
    X (lfo##n##_div,   "rate",  "LFO " #n " Division",   choice (list (kDivisions), 7)) \
    X (lfo##n##_mode,  "mode",  "LFO " #n " Mode",       choice (list (kLfoModes), 0)) \
    X (lfo##n##_trig,  "start", "LFO " #n " Start",      choice (list (kLfoTriggers), 0)) \
    X (lfo##n##_phase, "phase", "LFO " #n " Phase",      amount (0.0f)) \
    X (lfo##n##_fade,  "fade",  "LFO " #n " Fade In",    time (0.0f, 10.0f, 0.0f, 3.0f))

#define GS_ARP_STEP(X, n) X (arp_s##n, #n, "Arp Step " #n, amount (1.0f))

#define GS_PARAMS(X) \
    /* oscillator */ \
    X (osc_range,  "range", "Osc Range",       choice (list (kRanges), 1)) \
    X (osc_tune,   "tune",  "Osc Tune",        lin (-24.0f, 24.0f, 0.0f, Unit::semitones).voice().squared()) \
    X (osc_saw,    "saw",   "Saw Level",       amount (0.8f).voice()) \
    X (osc_pulse,  "pulse", "Pulse Level",     amount (0.0f).voice()) \
    X (osc_pw,     "width", "Pulse Width",     lin (0.05f, 0.95f, 0.5f, Unit::percent).voice()) \
    X (osc_sub,    "sub",   "Sub Level",       amount (0.0f).voice()) \
    X (osc_shape,  "shape", "Sub Shape",       amount (0.67f).voice()) \
    X (osc_noise,  "noise", "Noise Level",     amount (0.0f).voice()) \
    X (osc_tone,   "tone",  "Noise Tone",      amount (0.7f).voice()) \
    /* filters */ \
    X (hp_cut,     "hp",    "High-Pass Cutoff", freq (16.0f, 6000.0f, 16.0f).voice()) \
    X (lp_cut,     "cut",   "Filter Cutoff",    freq (20.0f, 20000.0f, 8000.0f).voice()) \
    X (lp_res,     "res",   "Filter Resonance", amount (0.1f).voice()) \
    X (lp_drive,   "drive", "Filter Drive",     amount (0.0f).voice()) \
    X (lp_slope,   "slope", "Filter Slope",     choice (list (kSlopes), 1)) \
    /* amp and pitch */ \
    X (amp_level,  "level", "Level",            amount (0.7f).voice()) \
    X (amp_pan,    "pan",   "Pan",              bipolar (0.0f).voice()) \
    X (amp_vel,    "touch", "Velocity To Level", amount (0.6f)) \
    X (vib_depth,  "vib",   "Vibrato Depth",    amount (0.0f).voice().squared()) \
    X (vib_rate,   "speed", "Vibrato Rate",     freq (0.1f, 20.0f, 5.5f).voice()) \
    X (glide,      "glide", "Glide Time",       time (0.0f, 5.0f, 0.0f, 3.0f)) \
    /* envelopes: env 1 always drives the level */ \
    GS_ENV_PARAMS (X, 1, 0.003f, 0.6f, 0.8f, 0.12f) \
    GS_ENV_PARAMS (X, 2, 0.003f, 0.5f, 0.3f, 0.2f) \
    GS_ENV_PARAMS (X, 3, 0.5f, 0.5f, 1.0f, 0.5f) \
    GS_ENV_PARAMS (X, 4, 0.003f, 0.2f, 0.0f, 0.2f) \
    GS_LFO_PARAMS (X, 1, 1.0f) \
    GS_LFO_PARAMS (X, 2, 0.3f) \
    GS_LFO_PARAMS (X, 3, 4.0f) \
    GS_LFO_PARAMS (X, 4, 0.1f) \
    /* players */ \
    X (vel_curve,   "curve", "Velocity Curve",   bipolar (0.0f)) \
    X (key_curve,   "curve", "Key Curve",        bipolar (0.0f)) \
    X (press_curve, "curve", "Pressure Curve",   bipolar (0.0f)) \
    X (macro1,     "one",   "Macro 1",          amount (0.0f)) \
    X (macro2,     "two",   "Macro 2",          amount (0.0f)) \
    X (macro3,     "three", "Macro 3",          amount (0.0f)) \
    X (macro4,     "four",  "Macro 4",          amount (0.0f)) \
    /* voices */ \
    X (voice_mode, "mode",   "Voice Mode",      choice (list (kVoiceModes), 0)) \
    X (voice_count, "voices", "Voices",         integer (1, 16, 8)) \
    X (uni_count,  "stack",  "Unison Stack",    integer (1, 8, 1)) \
    X (uni_detune, "detune", "Unison Detune",   amount (0.25f).voice()) \
    X (uni_width,  "spread", "Unison Spread",   amount (0.8f).voice()) \
    X (bend_range, "bend",   "Bend Range",      integer (0, 24, 2, Unit::semitones)) \
    X (mpe_on,     "mpe",    "MPE",             toggle (false)) \
    X (mpe_range,  "note bend", "MPE Bend Range", integer (1, 96, 48, Unit::semitones)) \
    X (tempo,      "tempo",  "Internal Tempo",  integer (30, 300, 120, Unit::beats)) \
    /* arpeggiator */ \
    X (arp_on,     "arp",    "Arp",             toggle (false)) \
    X (arp_mode,   "order",  "Arp Mode",        choice (list (kArpModes), 0)) \
    X (arp_oct,    "octaves", "Arp Octaves",    integer (1, 4, 1)) \
    X (arp_sync,   "sync",   "Arp Sync",        toggle (true)) \
    X (arp_rate,   "rate",   "Arp Rate",        freq (0.5f, 40.0f, 8.0f).global()) \
    X (arp_div,    "rate",   "Arp Division",    choice (list (kDivisions), 13)) \
    X (arp_gate,   "gate",   "Arp Gate",        amount (0.5f).global()) \
    X (arp_swing,  "swing",  "Arp Swing",       amount (0.0f).global()) \
    X (arp_hold,   "hold",   "Arp Hold",        toggle (false)) \
    X (arp_steps,  "steps",  "Arp Steps",       integer (1, 16, 16)) \
    GS_ARP_STEP (X, 1)  GS_ARP_STEP (X, 2)  GS_ARP_STEP (X, 3)  GS_ARP_STEP (X, 4) \
    GS_ARP_STEP (X, 5)  GS_ARP_STEP (X, 6)  GS_ARP_STEP (X, 7)  GS_ARP_STEP (X, 8) \
    GS_ARP_STEP (X, 9)  GS_ARP_STEP (X, 10) GS_ARP_STEP (X, 11) GS_ARP_STEP (X, 12) \
    GS_ARP_STEP (X, 13) GS_ARP_STEP (X, 14) GS_ARP_STEP (X, 15) GS_ARP_STEP (X, 16) \
    /* effects */ \
    X (cho_mode,   "chorus", "Chorus Mode",     choice (list (kChorusModes), 0)) \
    X (cho_rate,   "rate",   "Chorus Rate",     freq (0.05f, 12.0f, 0.5f).global()) \
    X (cho_depth,  "depth",  "Chorus Depth",    amount (0.5f).global()) \
    X (cho_mix,    "mix",    "Chorus Mix",      amount (0.5f).global()) \
    X (dly_on,     "delay",  "Delay",           toggle (false)) \
    X (dly_time,   "time",   "Delay Time",      logTime (0.01f, 2.0f, 0.375f).global()) \
    X (dly_sync,   "sync",   "Delay Sync",      toggle (true)) \
    X (dly_div,    "time",   "Delay Division",  choice (list (kDivisions), 8)) \
    X (dly_fbk,    "fbk",    "Delay Feedback",  amount (0.4f).global()) \
    X (dly_mix,    "mix",    "Delay Mix",       amount (0.3f).global()) \
    X (dly_hp,     "hp",     "Delay High-Pass", freq (20.0f, 2000.0f, 80.0f).global()) \
    X (dly_lp,     "lp",     "Delay Low-Pass",  freq (200.0f, 18000.0f, 4000.0f).global()) \
    X (dly_drive,  "drive",  "Delay Drive",     amount (0.3f)) \
    X (dly_wow,    "wow",    "Delay Wow",       amount (0.15f)) \
    X (dly_diff,   "smear",  "Delay Smear",     amount (0.0f)) \
    X (dly_ping,   "ping",   "Delay Ping-Pong", toggle (false)) \
    X (rev_on,     "reverb", "Reverb",          toggle (false)) \
    X (rev_decay,  "decay",  "Reverb Decay",    logTime (0.3f, 30.0f, 3.0f).global()) \
    X (rev_size,   "size",   "Reverb Size",     amount (0.5f).global()) \
    X (rev_mix,    "mix",    "Reverb Mix",      amount (0.3f).global()) \
    X (rev_damp,   "damp",   "Reverb Damping",  freq (800.0f, 18000.0f, 6000.0f).global()) \
    X (rev_bass,   "bass",   "Reverb Bass",     amount (0.6f).global()) \
    X (rev_pre,    "pre",    "Reverb Pre-Delay", time (0.0f, 0.3f, 0.02f, 2.0f)) \
    X (rev_width,  "width",  "Reverb Width",    amount (1.0f)) \
    X (rev_wow,    "wow",    "Reverb Movement", amount (0.3f))

//==============================================================================

enum class P : int
{
#define GS_X(id, label, name, def) id,
    GS_PARAMS (GS_X)
#undef GS_X
    count
};

inline constexpr int kNumParams = int (P::count);

inline constexpr std::array<ParamDef, size_t (kNumParams)> kParams {
#define GS_X(id, label, name, def) (def).called (#id, label, name),
    GS_PARAMS (GS_X)
#undef GS_X
};

constexpr int idx (P p) { return int (p); }
constexpr const ParamDef& def (P p) { return kParams[size_t (p)]; }
constexpr P offset (P p, int n) { return P (int (p) + n); }

int findParam (std::string_view id); // -1 if there is no such parameter

// Strides of the repeated groups, checked at compile time.
inline constexpr int kNumEnvs = 4, kNumLfos = 4, kNumMacros = 4, kNumArpSteps = 16;
inline constexpr int kEnvStride = idx (P::env2_a) - idx (P::env1_a);
inline constexpr int kLfoStride = idx (P::lfo2_rate) - idx (P::lfo1_rate);
static_assert (idx (P::env4_rc) - idx (P::env1_rc) == 3 * kEnvStride);
static_assert (idx (P::lfo4_fade) - idx (P::lfo1_fade) == 3 * kLfoStride);
static_assert (idx (P::arp_s16) - idx (P::arp_s1) == 15);
static_assert (idx (P::macro4) - idx (P::macro1) == 3);
} // namespace gs
