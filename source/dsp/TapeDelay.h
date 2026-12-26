#pragma once

// Stereo echo with the character of a tape/BBD unit: repeats get darker and
// thinner, saturate softly as feedback builds, wobble with wow and flutter, and
// bend in pitch when the time changes. Optional ping-pong.

#include "DelayLine.h"
#include "Filters.h"
#include "Lfo.h"

namespace gs2::dsp
{
    class TapeDelay
    {
    public:
        static constexpr float kMaxSeconds = 4.0f;

        struct Settings
        {
            bool on = false;
            float seconds = 0.375f;
            float feedback = 0.35f; // 0..1
            float mix = 0.25f;
            float toneHz = 6000.0f;
            float lowCutHz = 80.0f;
            float drive = 0.2f;   // 0..1
            float wow = 0.15f;    // 0..1
            float wowRate = 0.6f; // Hz
            bool pingPong = true;
        };

        void prepare (float sampleRate)
        {
            sr = sampleRate;
            const int maxSamples = static_cast<int> ((kMaxSeconds + 0.05f) * sampleRate);
            left.prepare (maxSamples);
            right.prepare (maxSamples);
            timeCoeff = 1.0f - std::exp (-1.0f / (0.12f * sampleRate));
            reset();
        }

        void reset() noexcept
        {
            left.clear();
            right.clear();
            toneL.reset();
            toneR.reset();
            lowL.reset();
            lowR.reset();
            time = target;
            enabler.gain = enabler.on ? 1.0f : 0.0f;
        }

        void set (const Settings& s, int rampSamples) noexcept
        {
            const bool wasIdle = enabler.idle();
            enabler.set (s.on, sr);
            target = std::clamp (s.seconds, 0.001f, kMaxSeconds) * sr;
            if (wasIdle)
                time = target; // don't sweep in from an old time when switching on
            feedback.set (std::clamp (s.feedback, 0.0f, 1.0f), rampSamples);
            mix.set (s.mix, rampSamples);
            toneG = OnePole::coeff (s.toneHz, sr);
            lowG = OnePole::coeff (s.lowCutHz, sr);
            driveGain = 1.0f + 3.0f * s.drive;
            wetMakeup = 1.0f + 0.5f * s.drive;
            wowDepth = s.wow * 0.0025f * sr;
            wowRate = s.wowRate;
            pingPong = s.pingPong;

            // Slow flutter wander, once per control tick
            flutter = wander.tick (rng, 0.02f, 200);
        }

        void process (float* l, float* r, int n) noexcept
        {
            if (enabler.idle())
            {
                feedback.value = feedback.target;
                mix.value = mix.target;
                return;
            }

            const float inc = wowRate / sr;
            for (int i = 0; i < n; ++i)
            {
                time += (target - time) * timeCoeff;
                wowPhase += inc;
                if (wowPhase >= 1.0f)
                    wowPhase -= 1.0f;
                const float wobble = (std::sin (kTwoPi * wowPhase) + 0.4f * flutter) * wowDepth;

                const float yL = left.readCubic (time + wobble);
                const float yR = right.readCubic (time + wobble * 0.85f + 0.0007f * sr * (pingPong ? 0.0f : 1.0f));

                const float fbGain = feedback.next();
                const float fbL = saturate (lowL.highpass (toneL.lowpass (yL, toneG), lowG)) * fbGain;
                const float fbR = saturate (lowR.highpass (toneR.lowpass (yR, toneG), lowG)) * fbGain;

                const float e = enabler.next();
                if (pingPong)
                {
                    left.push (0.5f * (l[i] + r[i]) * e + fbR);
                    right.push (fbL);
                }
                else
                {
                    left.push (l[i] * e + fbL);
                    right.push (r[i] * e + fbR);
                }

                const float m = mix.next() * e * wetMakeup;
                l[i] += m * yL;
                r[i] += m * yR;
            }
        }

    private:
        float saturate (float x) const noexcept { return fastTanh (x * driveGain) / driveGain; }

        float sr = 48000.0f;
        DelayLine left, right;
        OnePole toneL, toneR, lowL, lowR;
        float toneG = 0.5f, lowG = 0.01f;
        float target = 1000.0f, time = 1000.0f, timeCoeff = 0.001f;
        float driveGain = 1.0f, wetMakeup = 1.0f;
        float wowDepth = 0.0f, wowRate = 0.6f, wowPhase = 0.0f, flutter = 0.0f;
        bool pingPong = true;
        Ramp feedback, mix;
        Enabler enabler;
        Wander wander;
        Random rng { 0xDE1A7u };
    };
} // namespace gs2::dsp
