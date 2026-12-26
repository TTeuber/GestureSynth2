#pragma once

// One synth voice: DCO + noise -> HPF -> VCF -> VCA, with 4 envelopes, 4 LFOs,
// vibrato, glide and analog drift. Runs on the engine's control grid: tick()
// sets per-sample ramps for the next stretch, and render() plays them out.

#include "../dsp/Envelope.h"
#include "../dsp/Filters.h"
#include "../dsp/Lfo.h"
#include "../dsp/Oscillator.h"
#include "LfoShapes.h"
#include "Params.h"

#include <array>
#include <cstdint>

namespace gs2
{
    inline constexpr int kControlInterval = 32; // samples between modulation updates

    // Per-tick information the engine computes for each voice
    struct VoiceTickInput
    {
        float bendSemitones = 0.0f;
        const LfoTables* lfoTables = nullptr;
        std::array<bool, kNumLfos> lfoGlobal {};
        std::array<float, kNumLfos> globalLfoValue {};
        std::array<float, kNumLfos> lfoHz {};        // rate after tempo sync
        std::array<float, kNumLfos> lfoForcePhase {}; // >= 0 when locked to the host
        float drift = 0.0f;
    };

    struct NoteStart
    {
        int note = 60;
        int channel = 1;
        float velocity = 1.0f; // after the velocity curve
        float random = 0.0f;   // per-note random source, -1..1
        bool retrigger = true; // false = legato: change pitch only
        std::array<float, kNumLfos> lfoStartPhase {};
    };

    class Voice
    {
    public:
        void prepare (float sampleRate, uint32_t seed) noexcept;
        void reset() noexcept;

        void start (const NoteStart& s) noexcept;
        void release() noexcept;
        void kill() noexcept;

        /** Control update: advances envelopes/LFOs by n samples and sets the ramps for the next n samples.
            vp holds the plain value of every parameter as this voice sees it (with modulation). */
        void tick (const float* vp, const VoiceTickInput& in, int n) noexcept;

        /** Adds n samples (n <= the last tick's length) into the output */
        void render (float* outL, float* outR, int n) noexcept;

        bool isActive() const noexcept { return envs[0].isActive(); }
        bool isReleasing() const noexcept { return envs[0].isReleasing(); }
        // Still has output to play out (the amp ramp finishes after the envelope ends)
        bool isAudible() const noexcept { return isActive() || std::abs (gainL.value) > 1.0e-6f || std::abs (gainR.value) > 1.0e-6f; }

        float envValue (int e) const noexcept { return envs[static_cast<size_t> (e)].getValue(); }
        const dsp::Envelope& env (int e) const noexcept { return envs[static_cast<size_t> (e)]; }
        float lfoValue (int l) const noexcept { return lfoOut[static_cast<size_t> (l)]; }
        float lfoPhase (int l) const noexcept { return lfoDisplayPhase[static_cast<size_t> (l)]; }
        float pitchHz() const noexcept { return dco.centreHz(); }
        float level() const noexcept { return ampLevel; }

        // --- Bookkeeping used by the engine's voice allocator -----------------
        int note = -1;
        int channel = 1;
        float velocity = 0.0f;
        float random = 0.0f;
        float key = 0.0f;       // key-tracking source, -1..1
        float polyPressure = 0.0f;
        bool held = false;      // key is down
        bool sustained = false; // key is up but the sustain pedal holds it
        uint64_t startOrder = 0;
        uint64_t releaseOrder = 0;

    private:
        void updateFilterMode (int type) noexcept;

        float sr = 48000.0f;
        dsp::Random rng;

        dsp::Dco dco;
        dsp::Noise noise;
        std::array<dsp::Svf, 2> hpf;
        std::array<dsp::Ladder, 2> ladder;
        std::array<dsp::Svf, 2> svf;
        int filterType = 0; // 0 = 24 dB ladder, 1 = 12 dB SVF

        std::array<dsp::Envelope, kNumEnvs> envs;
        std::array<dsp::Lfo, kNumLfos> lfos;
        std::array<float, kNumLfos> lfoOut {};
        std::array<float, kNumLfos> lfoDisplayPhase {};

        // Ramped per sample
        dsp::Ramp lpG, lpK, hpG, inGain, gainL, gainR;

        // Pitch
        float targetNote = 60.0f;
        float currentNote = 60.0f;
        bool hasPlayed = false;
        float vibPhase = 0.0f;
        float sinceStart = 0.0f; // seconds since the last retrigger
        float noteDrift = 0.0f;  // fixed per-note detune, -1..1

        std::array<dsp::Wander, dsp::Dco::kMaxUnison> pitchWander;
        dsp::Wander cutoffWander;

        float ampLevel = 0.0f;
        bool fresh = true; // started from silence: snap all ramps on the first tick
    };
} // namespace gs2
