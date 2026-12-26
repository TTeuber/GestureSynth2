#pragma once

#include "Arp.h"
#include "Effects.h"
#include "Halfband.h"
#include "Voice.h"

#include <atomic>

namespace gs
{
inline constexpr int kMaxVoices = 16;

struct Transport
{
    double bpm = 0.0; // 0 when the host has no tempo
    double beats = 0.0;
    bool playing = false;
};

struct Event
{
    enum Type : uint8_t { noteOn, noteOff, bend, pressure, notePressure, slide, wheel, expression, sustain, allOff };

    int offset = 0; // samples from the start of the block
    Type type = noteOn;
    uint8_t channel = 0;     // 0..15 for MIDI, kScreenChannel for the on-screen keys
    uint8_t note = 0;
    float value = 0.0f;      // bend is -1..1 (semitones for the on-screen keys), the rest 0..1
};

inline constexpr int kScreenChannel = 16;
inline constexpr int kNumChannels = 17;

// Modulation that is edited as a whole rather than as parameters.
struct ModSetup
{
    Routes routes {};
    std::array<LfoTable, kNumLfos> tables {};
};

// A picture of the engine for the UI, written once per block.
struct Meters
{
    std::array<std::atomic<float>, size_t (kNumParams)> values {}; // modulated 0..1, destinations only
    std::array<std::atomic<float>, size_t (kNumSources)> sources {};
    std::array<std::atomic<float>, kNumLfos> lfoPhases {};
    std::array<std::atomic<int>, kNumEnvs> envStages {};
    std::array<std::atomic<float>, kNumEnvs> envProgress {};
    std::array<std::atomic<float>, 2> peaks {};     // highest since last read
    std::array<std::atomic<uint32_t>, 4> notes {};  // one bit per sounding note
    std::atomic<int> arpStep { -1 }, voices { 0 };
};

class Engine
{
public:
    Engine();

    void prepare (double sampleRate);
    void reset();

    // values are 0..1, one per parameter. Call before process whenever they change.
    void setParams (const ParamValues& normalised);
    void setMod (const ModSetup& m) { mod = m; }

    // Adds one event for the next process call. Offsets must not decrease.
    void push (const Event& e);

    // Replaces left and right with the next n samples.
    void process (float* left, float* right, int n, const Transport& transport);

    Meters meters;

    int activeVoices() const;
    float tailSeconds() const;

private:
    static constexpr int kMaxTick = 128;

    struct Channel
    {
        float bend = 0.0f, pressure = 0.0f, slide = 0.0f;
        bool sustain = false;
    };
    struct HeldNote
    {
        int note = 0, channel = 0;
        float velocity = 0.0f;
    };

    float value (P p) const { return real[size_t (idx (p))]; }
    bool isOn (P p) const { return value (p) > 0.5f; }

    void updateParams();
    void startTick();
    void updateSettings();
    void updateGlobals();
    void handle (const Event& e);
    void switchArp();
    void tickArp();
    Expression expressionFor (const Voice& v) const;
    void renderEffects (float* left, float* right, int n);
    void publish();

    // What the arpeggiator, or the keys directly, play.
    struct Player
    {
        Engine& engine;
        void noteOn (int note, int channel, float velocity) { engine.playNote (note, channel, velocity); }
        void noteOff (int note, int channel) { engine.stopNote (note, channel); }
    };
    void playNote (int note, int channel, float velocity);
    void stopNote (int note, int channel);
    void releaseAll();
    void setSustain (int channel, bool down);
    bool isSustained (int channel) const;
    Voice& chooseVoice (int note, int channel);

    double sampleRate = 48000.0;
    int oversample = kOversample;
    int tickLength = 16, tickPosition = 0;

    ParamValues targets {}, norm {}, real {};
    bool snapParams = true;
    ModSetup mod;
    TickContext context;

    std::array<Voice, kMaxVoices> voices;
    int newest = 0;
    uint64_t age = 0;
    float lastPitch = -1.0f;
    std::array<HeldNote, 32> stackNotes {}; // keys held in mono modes, oldest first
    int stackSize = 0;
    int lastMode = 0;

    std::array<Channel, kNumChannels> channels {};
    std::array<float, 128> polyPressure {}, screenBend {}, screenSlide {};
    float wheel = 0.0f, expression = 0.0f, wheelNow = 0.0f, expressionNow = 0.0f;

    std::array<Lfo, kNumLfos> sharedLfos;
    SourceValues globalSources {};
    ParamValues globalValues {};

    Arp arp;
    bool arpWasOn = false, arpWasHold = false;
    double arpClock = 0.0;
    Random random;

    double beats = 0.0, bpm = 120.0;
    bool songPlaying = false;

    std::array<Event, 1024> queue {};
    int queued = 0;

    std::array<float, size_t (kMaxTick * kOversample)> osLeft {}, osRight {};
    std::array<Halfband, 2> decimators;
    Chorus chorus;
    Delay delay;
    Reverb reverb;
};
} // namespace gs
