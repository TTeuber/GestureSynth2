#pragma once

// The complete synth engine: voices, modulation, arpeggiator, effects.
// Plain C++ (no JUCE). All methods except the publishing buffers are called
// from the audio thread only.

#include "LfoShapes.h"
#include "Modulation.h"
#include "Params.h"
#include "Telemetry.h"
#include "TripleBuffer.h"

#include <array>
#include <atomic>
#include <memory>

namespace gs2
{
    struct Transport
    {
        double bpm = 120.0;
        double ppqAtBlockStart = 0.0;
        bool hostPlaying = false;
        bool hostHasTempo = false;
    };

    using ParamSources = std::array<const std::atomic<float>*, kNumParams>;

    class Engine
    {
    public:
        Engine();
        ~Engine();

        Engine (const Engine&) = delete;
        Engine& operator= (const Engine&) = delete;

        // Plain parameter values, read once per block. Must outlive the engine.
        void setParameterSources (const ParamSources& sources);

        void prepare (double sampleRate, int maxBlockSize);
        void reset();

        // --- Block processing (audio thread) ---------------------------------
        void beginBlock (const Transport& transport, int numSamples);
        void render (float* left, float* right, int numSamples); // may be called several times per block
        void endBlock();

        // --- MIDI (audio thread). Channels are 1-16, values normalised. -------
        void noteOn (int channel, int note, float velocity);
        void noteOff (int channel, int note, float velocity);
        void pitchBend (int channel, float value);          // -1 .. 1
        void controller (int channel, int number, float value); // 0 .. 1
        void channelPressure (int channel, float value);
        void polyPressure (int channel, int note, float value);
        void allNotesOff();
        void allSoundOff();

        // --- Cross-thread exchange (single writer / single reader each) -------
        TripleBuffer<RoutingTable>& routingInput() noexcept;  // writer: message thread
        TripleBuffer<LfoTables>& lfoTableInput() noexcept;     // writer: message thread
        TripleBuffer<Telemetry>& telemetryOutput() noexcept;   // reader: message thread

        int getActiveVoiceCount() const noexcept;

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
} // namespace gs2
