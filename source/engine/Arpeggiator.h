#pragma once

// Arpeggiator note logic: which keys are held (with latch and sustain pedal)
// and which notes each step plays. Timing lives in the engine, so this class
// stays a pure, easily tested pattern generator.

#include "../dsp/Math.h"

#include <algorithm>
#include <array>
#include <cstdint>

namespace gs2
{
    class Arpeggiator
    {
    public:
        static constexpr int kMaxKeys = 32;
        static constexpr int kMaxStepNotes = kMaxKeys;

        enum class Mode : int { Up, Down, UpDown, DownUp, Random, Order, Chord };

        struct Key
        {
            int note = 0;
            int channel = 1;
            float velocity = 0.0f;
            uint32_t order = 0;
            bool down = false;  // physically held
            bool pedal = false; // released while the sustain pedal is down
        };

        void clear() noexcept
        {
            numKeys = 0;
            restart();
        }

        void restart() noexcept
        {
            step = 0;
            lastRandom = -1;
        }

        bool hasNotes() const noexcept { return numKeys > 0; }
        int size() const noexcept { return numKeys; }
        const Key& key (int i) const noexcept { return keys[static_cast<size_t> (i)]; }

        bool anyDown() const noexcept
        {
            for (int i = 0; i < numKeys; ++i)
                if (keys[static_cast<size_t> (i)].down)
                    return true;
            return false;
        }

        void keyDown (int note, int channel, float velocity, bool latch) noexcept
        {
            // With latch on, the first key of a new gesture replaces the latched chord
            if (latch && ! anyDown())
                numKeys = 0;
            remove (note, channel);
            if (numKeys == kMaxKeys)
                removeAt (0);
            keys[static_cast<size_t> (numKeys++)] = { note, channel, velocity, ++orderCounter, true, false };
        }

        void keyUp (int note, int channel, bool latch, bool sustain) noexcept
        {
            for (int i = 0; i < numKeys; ++i)
            {
                auto& k = keys[static_cast<size_t> (i)];
                if (k.note == note && k.channel == channel && k.down)
                {
                    k.down = false;
                    k.pedal = sustain;
                    if (! latch && ! sustain)
                        removeAt (i);
                    return;
                }
            }
        }

        /** Sustain pedal or latch released: drop keys that are no longer held by anything */
        void releaseHeld (bool latch, bool sustain) noexcept
        {
            if (latch)
                return;
            for (int i = numKeys - 1; i >= 0; --i)
            {
                auto& k = keys[static_cast<size_t> (i)];
                if (! sustain)
                    k.pedal = false;
                if (! k.down && ! k.pedal)
                    removeAt (i);
            }
        }

        /** Notes for the next step. Returns how many were written to `out`. */
        int nextStep (Mode mode, int octaves, dsp::Random& rng, Key* out) noexcept
        {
            if (numKeys == 0)
                return 0;
            octaves = std::clamp (octaves, 1, 4);

            std::array<Key, kMaxKeys> base {};
            std::copy (keys.begin(), keys.begin() + numKeys, base.begin());
            if (mode == Mode::Order)
                std::sort (base.begin(), base.begin() + numKeys, [] (const Key& a, const Key& b) { return a.order < b.order; });
            else
                std::sort (base.begin(), base.begin() + numKeys, [] (const Key& a, const Key& b) { return a.note < b.note; });

            if (mode == Mode::Chord)
            {
                const int octave = step % octaves;
                ++step;
                int count = 0;
                for (int i = 0; i < numKeys; ++i)
                {
                    Key k = base[static_cast<size_t> (i)];
                    k.note += 12 * octave;
                    if (k.note <= 127)
                        out[count++] = k;
                }
                return count;
            }

            // One cycle through every note in every octave
            const int span = numKeys * octaves;
            int length = span;
            if (mode == Mode::UpDown || mode == Mode::DownUp)
                length = span > 2 ? span * 2 - 2 : span;

            int position = 0;
            if (mode == Mode::Random)
            {
                position = static_cast<int> (rng.next01() * static_cast<float> (span));
                if (span > 1 && position == lastRandom)
                    position = (position + 1 + static_cast<int> (rng.next01() * static_cast<float> (span - 1))) % span;
                lastRandom = position;
            }
            else
            {
                const int s = step % length;
                switch (mode)
                {
                    case Mode::Down: position = span - 1 - s; break;
                    case Mode::UpDown: position = s < span ? s : length - s; break;
                    case Mode::DownUp: position = s < span ? span - 1 - s : s - span + 1; break;
                    case Mode::Up:
                    case Mode::Order:
                    case Mode::Random:
                    case Mode::Chord: position = s; break;
                }
            }
            ++step;

            Key k = base[static_cast<size_t> (position % numKeys)];
            k.note += 12 * (position / numKeys);
            if (k.note > 127)
                k.note -= 12 * ((k.note - 127 + 11) / 12);
            out[0] = k;
            return 1;
        }

    private:
        void remove (int note, int channel) noexcept
        {
            for (int i = numKeys - 1; i >= 0; --i)
                if (keys[static_cast<size_t> (i)].note == note && keys[static_cast<size_t> (i)].channel == channel)
                    removeAt (i);
        }

        void removeAt (int i) noexcept
        {
            std::move (keys.begin() + i + 1, keys.begin() + numKeys, keys.begin() + i);
            --numKeys;
        }

        std::array<Key, kMaxKeys> keys {};
        int numKeys = 0;
        uint32_t orderCounter = 0;
        int step = 0;
        int lastRandom = -1;
    };
} // namespace gs2
