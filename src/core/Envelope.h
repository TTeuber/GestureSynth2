#pragma once

#include "Maths.h"

namespace gs
{
struct EnvSettings
{
    float attack = 0.003f, decay = 0.5f, sustain = 0.8f, release = 0.1f; // seconds, seconds, 0..1, seconds
    float attackCurve = 0.3f, decayCurve = 0.6f, releaseCurve = 0.6f;
};

// ADSR advanced once per control tick. Every stage starts from wherever the level
// currently is, so retriggering or releasing early never jumps.
class Envelope
{
public:
    enum Stage { idle, attack, decay, sustain, release };

    void noteOn() { begin (attack); }
    void noteOff()
    {
        if (stage != idle && stage != release)
            begin (release);
    }
    void reset() { stage = idle; level = 0.0f; progress = 0.0f; }

    float tick (const EnvSettings& s, float seconds)
    {
        switch (stage)
        {
            case idle: return level = 0.0f;

            case attack:
                if (advance (s.attack, seconds))
                    begin (decay, 1.0f);
                else
                    level = lerp (from, 1.0f, curve (progress, s.attackCurve));
                break;

            case decay:
                if (advance (s.decay, seconds))
                    begin (sustain, s.sustain);
                else
                    level = lerp (from, s.sustain, curve (progress, s.decayCurve));
                break;

            case sustain:
                level += (s.sustain - level) * 0.05f; // follow edits to sustain without stepping
                break;

            case release:
                if (advance (s.release, seconds))
                    reset();
                else
                    level = lerp (from, 0.0f, curve (progress, s.releaseCurve));
                break;
        }
        return level;
    }

    bool active() const { return stage != idle; }
    bool releasing() const { return stage == release; }
    float value() const { return level; }
    Stage currentStage() const { return stage; }
    float stageProgress() const { return progress; }

private:
    void begin (Stage s) { begin (s, level); }
    void begin (Stage s, float startLevel)
    {
        stage = s;
        level = from = startLevel;
        progress = 0.0f;
    }
    bool advance (float duration, float seconds)
    {
        progress += seconds / std::max (duration, 0.0005f);
        return progress >= 1.0f;
    }

    Stage stage = idle;
    float level = 0.0f, from = 0.0f, progress = 0.0f;
};
} // namespace gs
