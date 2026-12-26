#pragma once

// ADSR envelope with bendable segments, run on the control grid.
//
// Segment shapes use bendCurve() so the UI can draw the exact same curves:
//   attack  : start -> 1        v = start + (1 - start) * bend(t, attackCurve)
//   decay   : 1 -> sustain      v = sus + (1 - sus) * (1 - bend(t, decayCurve))
//   release : level -> 0        v = level * (1 - bend(t, releaseCurve))
// Retriggering starts the attack from the current level, so it never clicks.

#include "Math.h"

#include <cstdint>

namespace gs2::dsp
{
    class Envelope
    {
    public:
        enum class Stage : uint8_t { Idle, Attack, Decay, Sustain, Release };

        struct Params
        {
            float attack = 0.002f; // seconds
            float decay = 0.5f;
            float sustain = 0.8f;  // 0..1
            float release = 0.3f;
            float attackCurve = 0.0f; // -1..1
            float decayCurve = 0.0f;
            float releaseCurve = 0.0f;
        };

        void prepare (float sampleRate) noexcept { sr = sampleRate; }

        void trigger() noexcept
        {
            start = value;
            stage = Stage::Attack;
            t = 0.0f;
        }

        void release() noexcept
        {
            if (stage == Stage::Idle || stage == Stage::Release)
                return;
            start = value;
            stage = Stage::Release;
            t = 0.0f;
        }

        void kill() noexcept
        {
            stage = Stage::Idle;
            value = start = t = 0.0f;
        }

        /** Advances by `samples` and returns the new level */
        float advance (const Params& p, int samples) noexcept
        {
            float remaining = static_cast<float> (samples);
            while (remaining > 0.0f)
            {
                float seconds = 0.0f;
                switch (stage)
                {
                    case Stage::Attack: seconds = p.attack; break;
                    case Stage::Decay: seconds = p.decay; break;
                    case Stage::Release: seconds = p.release; break;
                    case Stage::Idle:
                    case Stage::Sustain: remaining = 0.0f; continue;
                }
                const float length = std::max (1.0f, seconds * sr);
                const float needed = (1.0f - t) * length;
                if (remaining < needed)
                {
                    t += remaining / length;
                    remaining = 0.0f;
                }
                else
                {
                    remaining -= needed;
                    finishStage();
                }
            }
            value = compute (p);
            return value;
        }

        float getValue() const noexcept { return value; }
        Stage getStage() const noexcept { return stage; }
        float getProgress() const noexcept { return t; }
        bool isActive() const noexcept { return stage != Stage::Idle; }
        bool isReleasing() const noexcept { return stage == Stage::Release; }

    private:
        void finishStage() noexcept
        {
            t = 0.0f;
            switch (stage)
            {
                case Stage::Attack: stage = Stage::Decay; break;
                case Stage::Decay: stage = Stage::Sustain; break;
                case Stage::Release:
                    stage = Stage::Idle;
                    start = 0.0f;
                    break;
                case Stage::Idle:
                case Stage::Sustain: break;
            }
        }

        float compute (const Params& p) const noexcept
        {
            switch (stage)
            {
                case Stage::Attack: return start + (1.0f - start) * bendCurve (t, p.attackCurve);
                case Stage::Decay: return p.sustain + (1.0f - p.sustain) * (1.0f - bendCurve (t, p.decayCurve));
                case Stage::Sustain: return p.sustain;
                case Stage::Release: return start * (1.0f - bendCurve (t, p.releaseCurve));
                case Stage::Idle: break;
            }
            return 0.0f;
        }

        float sr = 48000.0f;
        Stage stage = Stage::Idle;
        float t = 0.0f;     // progress through the current stage, 0..1
        float start = 0.0f; // level the attack or release started from
        float value = 0.0f;
    };
} // namespace gs2::dsp
