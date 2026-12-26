#pragma once

// Snapshot of what the engine is doing, published from the audio thread for
// the UI to animate (live modulation, envelope playheads, LFO phases, scope).

#include "Modulation.h"
#include "Params.h"

#include <array>
#include <cstdint>

namespace gs2
{
    inline constexpr int kMaxVoices = 16;
    inline constexpr int kScopeSize = 1024;

    struct VoiceTelemetry
    {
        int8_t note = -1;
        uint8_t active = 0;
        uint8_t held = 0;
        float level = 0.0f;
        float pitchHz = 0.0f;
        // Per envelope: stage (0 idle, 1 attack, 2 decay, 3 sustain, 4 release), progress in stage, value
        std::array<std::array<float, 3>, kNumEnvs> env {};
        std::array<float, kNumLfos> lfoPhase {};
    };

    struct Telemetry
    {
        uint32_t counter = 0;

        // Live (modulated) normalised value of every parameter. Per-voice
        // destinations report the most recently started voice.
        std::array<float, kNumParams> liveNorm {};

        // Current value of every source (newest voice for per-voice sources)
        std::array<float, kNumSources> source {};
        std::array<float, kNumLfos> lfoPhase {};

        std::array<VoiceTelemetry, kMaxVoices> voices {};
        int newestVoice = -1;
        int activeVoices = 0;

        // Most recent output (mono), oldest sample first
        std::array<float, kScopeSize> scope {};
        float scopeHz = 0.0f; // pitch of the newest voice, for a stable scope
        std::array<float, 2> peak {};

        float bpm = 120.0f;
        int arpNote = -1;
    };
} // namespace gs2
