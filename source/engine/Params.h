#pragma once

// The single source of truth for every parameter in Gesture Synth 2.
//
// Everything else is derived from this table: the host-automatable parameters
// (APVTS), the list of modulation destinations, value formatting, and the
// parameter descriptions sent to the web UI. To add a parameter: add an entry
// to `P` (keep groups contiguous) and describe it in Params.cpp.

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace gs2
{
    enum class P : uint16_t
    {
        // --- Global / voice ---------------------------------------------------
        Master,
        Polyphony,
        VoiceMode,
        Glide,
        BendRange,
        MpeOn,
        MpeBendRange,
        VelCurve,
        KeyCurve,
        AmpVel,
        Pan,
        Tempo,
        Drift,

        // --- Oscillator (DCO) -------------------------------------------------
        OscRange,
        OscTune,
        OscFine,
        OscShape,
        OscPw,
        OscLevel,
        SubLevel,
        SubShape,
        SubOctave,
        NoiseLevel,
        NoiseTone,
        UniVoices,
        UniDetune,
        UniSpread,

        // --- Filters ----------------------------------------------------------
        HpfCutoff,
        Cutoff,
        Reso,
        Drive,
        FilterType,
        FilterKey,

        // --- Vibrato (dedicated LFO -> pitch, like the Juno's LFO/DCO slider) --
        VibRate,
        VibDepth,
        VibDelay,

        // --- Envelopes (4 x 7, contiguous) -------------------------------------
        Env1Attack, Env1Decay, Env1Sustain, Env1Release, Env1AttackCurve, Env1DecayCurve, Env1ReleaseCurve,
        Env2Attack, Env2Decay, Env2Sustain, Env2Release, Env2AttackCurve, Env2DecayCurve, Env2ReleaseCurve,
        Env3Attack, Env3Decay, Env3Sustain, Env3Release, Env3AttackCurve, Env3DecayCurve, Env3ReleaseCurve,
        Env4Attack, Env4Decay, Env4Sustain, Env4Release, Env4AttackCurve, Env4DecayCurve, Env4ReleaseCurve,

        // --- LFOs (4 x 8, contiguous) -------------------------------------------
        Lfo1Rate, Lfo1Sync, Lfo1Div, Lfo1Mode, Lfo1Trig, Lfo1Global, Lfo1Delay, Lfo1Phase,
        Lfo2Rate, Lfo2Sync, Lfo2Div, Lfo2Mode, Lfo2Trig, Lfo2Global, Lfo2Delay, Lfo2Phase,
        Lfo3Rate, Lfo3Sync, Lfo3Div, Lfo3Mode, Lfo3Trig, Lfo3Global, Lfo3Delay, Lfo3Phase,
        Lfo4Rate, Lfo4Sync, Lfo4Div, Lfo4Mode, Lfo4Trig, Lfo4Global, Lfo4Delay, Lfo4Phase,

        // --- Macros -------------------------------------------------------------
        Macro1, Macro2, Macro3, Macro4,

        // --- Arpeggiator ----------------------------------------------------------
        ArpOn,
        ArpMode,
        ArpOctaves,
        ArpRate,
        ArpGate,
        ArpSwing,
        ArpLatch,

        // --- Effects --------------------------------------------------------------
        ChorusOn,
        ChorusRate,
        ChorusDepth,
        ChorusMix,

        DelayOn,
        DelayTime,
        DelaySync,
        DelayDiv,
        DelayFeedback,
        DelayMix,
        DelayTone,
        DelayLowCut,
        DelayDrive,
        DelayWow,
        DelayWowRate,
        DelayPingPong,

        ReverbOn,
        ReverbSize,
        ReverbDecay,
        ReverbDamp,
        ReverbPreDelay,
        ReverbMod,
        ReverbLowCut,
        ReverbMix,

        Count
    };

    inline constexpr int kNumParams = static_cast<int> (P::Count);
    inline constexpr int kNumEnvs = 4;
    inline constexpr int kNumLfos = 4;
    inline constexpr int kNumMacros = 4;
    inline constexpr int kEnvStride = 7;
    inline constexpr int kLfoStride = 8;

    constexpr int idx (P p) noexcept { return static_cast<int> (p); }
    constexpr P pAt (int i) noexcept { return static_cast<P> (i); }

    // Field offsets inside an envelope / LFO group
    enum class EnvField : int { Attack, Decay, Sustain, Release, AttackCurve, DecayCurve, ReleaseCurve };
    enum class LfoField : int { Rate, Sync, Div, Mode, Trig, Global, Delay, Phase };

    constexpr P envParam (int env, EnvField f) noexcept { return pAt (idx (P::Env1Attack) + env * kEnvStride + static_cast<int> (f)); }
    constexpr P lfoParam (int lfo, LfoField f) noexcept { return pAt (idx (P::Lfo1Rate) + lfo * kLfoStride + static_cast<int> (f)); }
    constexpr P macroParam (int m) noexcept { return pAt (idx (P::Macro1) + m); }

    enum class Kind : uint8_t { Float, Int, Bool, Choice };
    enum class Mapping : uint8_t
    {
        Linear, // v = min + (max - min) * n
        Log,    // v = min * (max / min) ^ n          (frequencies, times; min > 0)
        Pow,    // v = min + (max - min) * n ^ curve  (curve > 1 = more resolution near min)
    };
    enum class Unit : uint8_t { None, Percent, Hz, Ms, Sec, Db, Semitones, Cents, Bpm, Voices, Octaves };

    // Where a modulated value is computed: per voice, or once for the whole synth.
    enum class ModScope : uint8_t { None, Voice, Global };

    struct ParamSpec
    {
        P id = P::Count;
        const char* key = "";    // stable ID used in state, presets, and the UI
        const char* name = "";   // full name shown to hosts
        const char* label = "";  // short lowercase label shown on the panel
        const char* group = "";  // section on the panel
        Kind kind = Kind::Float;
        float min = 0.0f;
        float max = 1.0f;
        float def = 0.0f;
        Mapping mapping = Mapping::Linear;
        float curve = 1.0f;          // exponent for Mapping::Pow
        Unit unit = Unit::None;
        ModScope mod = ModScope::None;
        const char* choices = "";    // '|' separated, for Kind::Choice
        int numChoices = 0;

        bool isModulatable() const noexcept { return mod != ModScope::None; }
        bool isDiscrete() const noexcept { return kind != Kind::Float; }

        // Normalised [0,1] <-> plain value
        float toPlain (float norm) const noexcept;
        float toNorm (float plain) const noexcept;
        float snap (float plain) const noexcept;

        std::string format (float plain) const;
        std::string choiceName (int index) const;
    };

    const std::array<ParamSpec, kNumParams>& paramSpecs();
    inline const ParamSpec& spec (P p) { return paramSpecs()[static_cast<size_t> (p)]; }

    // Returns P::Count if the key is unknown
    P paramFromKey (std::string_view key);

    // JSON description of every parameter, for the UI (and the spec snapshot test)
    std::string paramSpecsJson();

    // Tempo divisions shared by LFOs, delay and arpeggiator. Length in quarter notes.
    float divisionInBeats (int choiceIndex) noexcept;
    float arpDivisionInBeats (int choiceIndex) noexcept;
} // namespace gs2
