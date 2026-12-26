#pragma once

// Control-rate LFO: a drawn shape (lookup table), sample & hold, or smooth
// random drift. Runs free, restarts per note, or plays once like an envelope,
// and can fade in after a note starts.

#include "Math.h"

#include <cstdint>

namespace gs2::dsp
{
    class Lfo
    {
    public:
        enum class Mode : uint8_t { Shape, SampleHold, Drift };
        enum class Trig : uint8_t { Free, Retrig, Once };

        static constexpr int kTableSize = 2048; // table has kTableSize + 1 points

        struct Settings
        {
            float hz = 1.0f;
            Mode mode = Mode::Shape;
            Trig trig = Trig::Retrig;
            float phaseOffset = 0.0f;  // 0..1
            float fadeSeconds = 0.0f;
            const float* table = nullptr;
            float forcePhase = -1.0f;  // >= 0: lock to this phase (tempo sync to the host)
        };

        void prepare (float sampleRate) noexcept { sr = sampleRate; }

        /** Restart the cycle (note-on for retrig/once, or aligned to a free-running clock) */
        void restart (float startPhase, Random& rng) noexcept
        {
            phase = wrap01 (startPhase);
            elapsed = 0.0f;
            finished = false;
            held = rng.nextBipolar();
            driftFrom = driftTo;
            driftTo = rng.nextBipolar();
        }

        /** Restart only the fade-in (a new note on a global LFO) */
        void restartFade() noexcept { elapsed = 0.0f; }

        float advance (const Settings& s, int samples, Random& rng) noexcept
        {
            if (! finished)
            {
                const float previous = phase;
                if (s.forcePhase >= 0.0f)
                {
                    phase = wrap01 (s.forcePhase);
                    if (phase < previous - 0.5f)
                        newCycle (rng);
                }
                else
                {
                    phase += s.hz * static_cast<float> (samples) / sr;
                    if (phase >= 1.0f)
                    {
                        if (s.trig == Trig::Once)
                        {
                            phase = 0.99999f;
                            finished = true;
                        }
                        else
                        {
                            phase -= std::floor (phase);
                            newCycle (rng);
                        }
                    }
                }
            }

            out = shapeValue (s);
            elapsed += static_cast<float> (samples);
            if (s.fadeSeconds > 0.0f)
                out *= std::min (1.0f, elapsed / (s.fadeSeconds * sr));
            return out;
        }

        float getValue() const noexcept { return out; }
        float getPhase() const noexcept { return phase; }
        // Phase as drawn in the UI (includes the phase offset)
        float getDisplayPhase (float offset) const noexcept { return wrap01 (phase + offset); }

    private:
        void newCycle (Random& rng) noexcept
        {
            held = rng.nextBipolar();
            driftFrom = driftTo;
            driftTo = rng.nextBipolar();
        }

        float shapeValue (const Settings& s) const noexcept
        {
            switch (s.mode)
            {
                case Mode::SampleHold: return held;
                case Mode::Drift:
                {
                    const float x = phase;
                    const float smooth = x * x * (3.0f - 2.0f * x);
                    return driftFrom + (driftTo - driftFrom) * smooth;
                }
                case Mode::Shape:
                default:
                {
                    if (s.table == nullptr)
                        return 0.0f;
                    const float pos = wrap01 (phase + s.phaseOffset) * static_cast<float> (kTableSize);
                    const int i = std::min (kTableSize - 1, static_cast<int> (pos));
                    const float frac = pos - static_cast<float> (i);
                    return s.table[i] + (s.table[i + 1] - s.table[i]) * frac;
                }
            }
        }

        float sr = 48000.0f;
        float phase = 0.0f;
        float elapsed = 0.0f;
        float out = 0.0f;
        float held = 0.0f;
        float driftFrom = 0.0f, driftTo = 0.0f;
        bool finished = false;
    };

    /** Slow smooth random wander in [-1, 1], used for analog drift */
    class Wander
    {
    public:
        // Call once per control tick; seconds = rough time between new targets
        float tick (Random& rng, float coeff, int ticksPerChange) noexcept
        {
            if (--countdown <= 0)
            {
                target = rng.nextBipolar();
                countdown = ticksPerChange / 2 + static_cast<int> (rng.next01() * static_cast<float> (ticksPerChange));
            }
            value += (target - value) * coeff;
            return value;
        }

        void randomise (Random& rng) noexcept { value = target = rng.nextBipolar(); }
        float getValue() const noexcept { return value; }

    private:
        float value = 0.0f, target = 0.0f;
        int countdown = 0;
    };
} // namespace gs2::dsp
