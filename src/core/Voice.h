#pragma once

#include "Envelope.h"
#include "Filter.h"
#include "Lfo.h"
#include "Modulation.h"
#include "Oscillator.h"

namespace gs
{
using ParamValues = std::array<float, size_t (kNumParams)>;
using SourceValues = std::array<float, size_t (kNumSources)>;

inline constexpr int kMaxUnison = 8;
inline constexpr int kOversample = 2;

// What every voice needs to know for the current control tick.
struct TickContext
{
    const ParamValues* norm = nullptr; // smoothed 0..1 values
    const ParamValues* real = nullptr; // the same, in real units
    const Routes* routes = nullptr;
    const std::array<LfoTable, kNumLfos>* tables = nullptr;
    std::array<EnvSettings, kNumEnvs> envs {};
    std::array<LfoSettings, kNumLfos> lfos {};
    std::array<float, kNumLfos> sharedLfos {};      // values of the free and song LFOs
    std::array<float, kNumLfos> sharedPhases {};
    std::array<float, kNumMacros> macros {};
    float wheel = 0.0f, expression = 0.0f;
    float seconds = 0.0f;    // length of a tick
    float sampleRate = 48000.0f; // the oversampled rate
    int samples = 32;        // oversampled samples in a tick
};

// Per-note expression, already resolved from MPE, channel or on-screen gestures.
struct Expression
{
    float bendSemitones = 0.0f;
    float bend = 0.0f, pressure = 0.0f, slide = 0.0f;
};

class Voice
{
public:
    void prepare (uint32_t seed)
    {
        random.state = seed | 1u;
        for (size_t i = 0; i < kNumLfos; ++i)
            lfos[i].seed (random.next());
        kill();
    }

    void kill()
    {
        for (auto& e : envs)
            e.reset();
        for (auto& f : ladders) f.reset();
        for (auto& f : highs) f.reset();
        toneState = 0.0f;
        note = -1;
        held = sustained = false;
    }

    // glideFrom is the pitch to slide from, or negative to start on the note.
    void start (int newNote, int newChannel, float velocity, float glideFrom, bool retrigger, uint64_t age)
    {
        const bool wasSilent = ! active();
        note = newNote;
        channel = newChannel;
        startedAt = age;
        held = true;
        sustained = false;
        target = float (newNote);
        if (glideFrom >= 0.0f)
            pitch = glideFrom;
        else if (retrigger)
            pitch = target;

        if (! retrigger)
            return; // legato: only the pitch moves

        rawVelocity = velocity;
        randomValue = random.bi();
        noteSeconds = 0.0f;
        for (auto& e : envs)
            e.noteOn();
        for (auto& l : lfos)
            l.restart();
        vibratoPhase = 0.0f;
        fresh = true;

        if (wasSilent)
        {
            // Free-running oscillators, like a real one: phases are never aligned.
            for (auto& p : phases)
                p = random.uni();
            subPhase = random.uni();
            for (auto& f : ladders) f.reset();
            for (auto& f : highs) f.reset();
            amp.snap (0.0f);
            snapRamps = true;
        }
    }

    void release()
    {
        held = sustained = false;
        for (auto& e : envs)
            e.noteOff();
    }

    bool active() const { return note >= 0; }
    bool releasing() const { return envs[0].releasing(); }
    float loudness() const { return envs[0].value(); }

    void tick (const TickContext& c, const Expression& expression);
    void render (const TickContext& c, float* left, float* right, int offset, int count);

    int note = -1, channel = 0;
    bool held = false, sustained = false;
    uint64_t startedAt = 0;
    float pitch = 60.0f, target = 60.0f;

    std::array<Envelope, kNumEnvs> envs;
    std::array<Lfo, kNumLfos> lfos;
    SourceValues sources {};
    ParamValues modulated {}; // 0..1 values after modulation, for the display
    std::array<float, kNumLfos> lfoPhases {};

private:
    Random random;
    float rawVelocity = 0.0f, randomValue = 0.0f, noteSeconds = 0.0f, vibratoPhase = 0.0f;
    float bend = 0.0f, pressure = 0.0f, slide = 0.0f, bendSemitones = 0.0f;
    bool fresh = false, snapRamps = false;

    // Everything below runs at audio rate.
    std::array<float, kMaxUnison> phases {}, ratio {}, gainL {}, gainR {};
    float subPhase = 0.0f, toneState = 0.0f;
    int stack = 1;
    bool twoPole = false, wide = false;
    float toneCoeff = 1.0f, toneGain = 1.0f;
    Ramp inc, saw, pulse, width, sub, shape, noise, highG, ladderG, ladderK, ladderIn, ladderOut, amp, panL, panR;
    std::array<Ladder, 2> ladders;
    std::array<HighPass, 2> highs;
};
} // namespace gs
