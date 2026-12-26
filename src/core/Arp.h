#pragma once

#include "Maths.h"

#include <array>

namespace gs
{
enum class ArpMode { up, down, upDown, downUp, played, random, chord };

struct ArpSettings
{
    ArpMode mode = ArpMode::up;
    int octaves = 1, steps = 16;
    float gate = 0.5f, swing = 0.0f;
    bool hold = false;
    std::array<float, 16> levels {}; // velocity of each step, 0 is a rest
};

// Turns held keys into a pattern. It is told the position in steps every control
// tick and calls out.noteOn / out.noteOff; where that position comes from (host
// song position, internal clock, free rate) is the engine's business.
class Arp
{
public:
    struct Key
    {
        int note = 0, channel = 0;
        float velocity = 0.0f;
        bool down = false;
    };
    static constexpr int kMaxKeys = 24;

    void keyDown (int note, int channel, float velocity, bool hold)
    {
        if (hold && ! anyDown())
            numKeys = 0; // a new chord replaces the held one
        for (int i = 0; i < numKeys; ++i)
            if (keys[size_t (i)].note == note)
            {
                keys[size_t (i)] = { note, channel, velocity, true };
                return;
            }
        if (numKeys < kMaxKeys)
            keys[size_t (numKeys++)] = { note, channel, velocity, true };
    }

    void keyUp (int note, bool hold)
    {
        for (auto& k : keys)
            if (k.note == note)
                k.down = false;
        if (! hold)
            dropReleased();
    }

    void dropReleased()
    {
        int kept = 0;
        for (int i = 0; i < numKeys; ++i)
            if (keys[size_t (i)].down)
                keys[size_t (kept++)] = keys[size_t (i)];
        numKeys = kept;
    }

    void clearKeys() { numKeys = 0; }
    bool hasKeys() const { return numKeys > 0; }
    int currentStep() const { return shownStep; }

    // Starts the pattern from its first note at the next tick.
    void restart()
    {
        lastStep = kNone;
        counter = 0;
    }

    template <typename Out>
    void silence (Out& out)
    {
        for (int i = 0; i < numPlaying; ++i)
            out.noteOff (playing[size_t (i)].note, playing[size_t (i)].channel);
        numPlaying = 0;
        shownStep = -1;
    }

    // position counts steps; its whole part picks the step in the pattern.
    template <typename Out>
    void tick (double position, const ArpSettings& s, Random& random, Out& out)
    {
        if (numKeys == 0)
        {
            silence (out);
            restart();
            return;
        }

        // Swing pushes every second step late and shortens it by the same amount.
        const double late = double (s.swing) * 0.5;
        auto step = int64_t (std::floor (position));
        double inside = position - double (step);
        const bool odd = (step & 1) != 0;
        double length = 1.0;
        if (odd && inside < late)
        {
            --step;
            inside += 1.0;
            length = 1.0 + late;
        }
        else if (odd)
        {
            inside -= late;
            length = 1.0 - late;
        }
        else
        {
            length = 1.0 + late;
        }

        if (step != lastStep)
        {
            // The first step always sounds straight away, even mid-step.
            lastStep = step;
            const int slot = int (((step % s.steps) + s.steps) % s.steps);
            const float level = s.levels[size_t (slot)];
            if (level > 0.005f)
            {
                // New notes start before old ones stop, so a full gate plays legato.
                const auto old = playing;
                const int numOld = numPlaying;
                numPlaying = 0;
                choose (s, random, level, out);
                for (int i = 0; i < numOld; ++i)
                    if (! isPlaying (old[size_t (i)].note))
                        out.noteOff (old[size_t (i)].note, old[size_t (i)].channel);
            }
            else
            {
                silence (out);
            }
            shownStep = slot;
        }
        else if (s.gate < 0.995f && inside >= length * std::max (0.03, double (s.gate)))
        {
            const int shown = shownStep;
            silence (out);
            shownStep = shown;
        }
    }

private:
    static constexpr int64_t kNone = INT64_MIN;

    bool anyDown() const
    {
        for (int i = 0; i < numKeys; ++i)
            if (keys[size_t (i)].down)
                return true;
        return false;
    }
    bool isPlaying (int note) const
    {
        for (int i = 0; i < numPlaying; ++i)
            if (playing[size_t (i)].note == note)
                return true;
        return false;
    }

    template <typename Out>
    void start (Key k, float level, Out& out)
    {
        k.note = std::clamp (k.note, 0, 127);
        if (isPlaying (k.note) || numPlaying >= kMaxKeys)
            return;
        k.velocity = std::max (0.01f, k.velocity * level);
        playing[size_t (numPlaying++)] = k;
        out.noteOn (k.note, k.channel, k.velocity);
    }

    template <typename Out>
    void choose (const ArpSettings& s, Random& random, float level, Out& out)
    {
        auto order = keys;
        if (s.mode != ArpMode::played)
            std::sort (order.begin(), order.begin() + numKeys, [] (const Key& a, const Key& b) { return a.note < b.note; });

        if (s.mode == ArpMode::chord)
        {
            const int octave = int (counter++ % uint32_t (s.octaves));
            for (int i = 0; i < numKeys; ++i)
            {
                auto k = order[size_t (i)];
                k.note += 12 * octave;
                start (k, level, out);
            }
            return;
        }

        const int total = numKeys * s.octaves;
        const int c = int (counter++ % 0x7fffffffu);
        const int bounce = std::max (1, 2 * total - 2);
        const int there = c % bounce;
        const int back = there < total ? there : bounce - there;
        int i = 0;
        switch (s.mode)
        {
            case ArpMode::up:
            case ArpMode::played: i = c % total; break;
            case ArpMode::down: i = total - 1 - c % total; break;
            case ArpMode::upDown: i = back; break;
            case ArpMode::downUp: i = total - 1 - back; break;
            case ArpMode::random: i = int (random.next() % uint32_t (total)); break;
            case ArpMode::chord: break;
        }
        auto k = order[size_t (i % numKeys)];
        k.note += 12 * (i / numKeys);
        start (k, level, out);
    }

    std::array<Key, kMaxKeys> keys {}, playing {};
    int numKeys = 0, numPlaying = 0, shownStep = -1;
    int64_t lastStep = kNone;
    uint32_t counter = 0;
};
} // namespace gs
