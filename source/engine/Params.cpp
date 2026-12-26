#include "Params.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <unordered_map>

namespace gs2
{
    namespace
    {
        constexpr const char* kDivisions = "8/1|4/1|2/1|1/1|1/2|1/2d|1/2t|1/4|1/4d|1/4t|1/8|1/8d|1/8t|1/16|1/16d|1/16t|1/32";
        constexpr float kDivisionBeats[] = { 32.0f, 16.0f, 8.0f, 4.0f, 2.0f, 3.0f, 4.0f / 3.0f, 1.0f, 1.5f, 2.0f / 3.0f,
            0.5f, 0.75f, 1.0f / 3.0f, 0.25f, 0.375f, 1.0f / 6.0f, 0.125f };
        constexpr int kDiv1_4 = 7;
        constexpr int kDiv1_8d = 11;

        constexpr const char* kArpDivisions = "1/4|1/8|1/8t|1/16|1/16t|1/32";
        constexpr float kArpDivisionBeats[] = { 1.0f, 0.5f, 1.0f / 3.0f, 0.25f, 1.0f / 6.0f, 0.125f };

        int countChoices (const char* choices)
        {
            if (choices == nullptr || *choices == 0)
                return 0;
            int n = 1;
            for (const char* c = choices; *c != 0; ++c)
                if (*c == '|')
                    ++n;
            return n;
        }

        // Small fluent builder so the table below stays readable
        struct B
        {
            ParamSpec s;

            B (P id, const char* key, const char* name, const char* label, const char* group)
            {
                s.id = id;
                s.key = key;
                s.name = name;
                s.label = label;
                s.group = group;
            }

            B& range (float mn, float mx, float df) { s.min = mn; s.max = mx; s.def = df; return *this; }
            B& log() { s.mapping = Mapping::Log; return *this; }
            B& pow (float c) { s.mapping = Mapping::Pow; s.curve = c; return *this; }
            B& unit (Unit u) { s.unit = u; return *this; }
            B& voiceMod() { s.mod = ModScope::Voice; return *this; }
            B& globalMod() { s.mod = ModScope::Global; return *this; }
            B& integer (int mn, int mx, int df)
            {
                s.kind = Kind::Int;
                s.min = static_cast<float> (mn);
                s.max = static_cast<float> (mx);
                s.def = static_cast<float> (df);
                return *this;
            }
            B& toggle (bool df)
            {
                s.kind = Kind::Bool;
                s.min = 0.0f;
                s.max = 1.0f;
                s.def = df ? 1.0f : 0.0f;
                return *this;
            }
            B& choice (const char* choices, int df)
            {
                s.kind = Kind::Choice;
                s.choices = choices;
                s.numChoices = countChoices (choices);
                s.min = 0.0f;
                s.max = static_cast<float> (s.numChoices - 1);
                s.def = static_cast<float> (df);
                return *this;
            }
        };

        std::array<ParamSpec, kNumParams> buildTable()
        {
            std::array<ParamSpec, kNumParams> t {};
            std::array<bool, kNumParams> seen {};

            auto add = [&] (const B& b) {
                const auto i = static_cast<size_t> (b.s.id);
                if (seen[i])
                    throw std::logic_error ("duplicate parameter spec");
                seen[i] = true;
                t[i] = b.s;
            };

            // --- Global / voice ---------------------------------------------------
            add (B (P::Master, "master", "Master Volume", "vol", "out").range (-48.0f, 6.0f, -6.0f).unit (Unit::Db).globalMod());
            add (B (P::Polyphony, "polyphony", "Polyphony", "voices", "voice").integer (1, 16, 8).unit (Unit::Voices));
            add (B (P::VoiceMode, "voiceMode", "Voice Mode", "mode", "voice").choice ("poly|mono|legato", 0));
            add (B (P::Glide, "glide", "Glide Time", "glide", "voice").range (0.0f, 3000.0f, 0.0f).pow (3.0f).unit (Unit::Ms).voiceMod());
            add (B (P::BendRange, "bendRange", "Pitch Bend Range", "bend", "voice").integer (0, 24, 2).unit (Unit::Semitones));
            add (B (P::MpeOn, "mpeOn", "MPE", "mpe", "voice").toggle (false));
            add (B (P::MpeBendRange, "mpeBendRange", "MPE Bend Range", "mpe bend", "voice").integer (1, 96, 48).unit (Unit::Semitones));
            add (B (P::VelCurve, "velCurve", "Velocity Curve", "vel curve", "voice").range (-1.0f, 1.0f, 0.0f));
            add (B (P::KeyCurve, "keyCurve", "Key Curve", "key curve", "voice").range (-1.0f, 1.0f, 0.0f));
            add (B (P::AmpVel, "ampVel", "Velocity to Amp", "vel", "amp").range (0.0f, 1.0f, 0.6f).unit (Unit::Percent));
            add (B (P::Pan, "pan", "Pan", "pan", "amp").range (-1.0f, 1.0f, 0.0f).voiceMod());
            add (B (P::Tempo, "tempo", "Internal Tempo", "bpm", "voice").range (40.0f, 240.0f, 120.0f).unit (Unit::Bpm));
            add (B (P::Drift, "drift", "Analog Drift", "drift", "dco").range (0.0f, 1.0f, 0.15f).unit (Unit::Percent));

            // --- Oscillator ---------------------------------------------------------
            add (B (P::OscRange, "oscRange", "Range", "range", "dco").choice ("32'|16'|8'|4'|2'", 2));
            add (B (P::OscTune, "oscTune", "Tune", "tune", "dco").range (-24.0f, 24.0f, 0.0f).unit (Unit::Semitones).voiceMod());
            add (B (P::OscFine, "oscFine", "Fine Tune", "fine", "dco").range (-100.0f, 100.0f, 0.0f).unit (Unit::Cents).voiceMod());
            add (B (P::OscShape, "oscShape", "Saw / Pulse", "shape", "dco").range (0.0f, 1.0f, 0.0f).unit (Unit::Percent).voiceMod());
            add (B (P::OscPw, "oscPw", "Pulse Width", "pw", "dco").range (0.5f, 0.95f, 0.5f).unit (Unit::Percent).voiceMod());
            add (B (P::OscLevel, "oscLevel", "Oscillator Level", "dco", "dco").range (0.0f, 1.0f, 0.8f).unit (Unit::Percent).voiceMod());
            add (B (P::SubLevel, "subLevel", "Sub Level", "sub", "dco").range (0.0f, 1.0f, 0.0f).unit (Unit::Percent).voiceMod());
            add (B (P::SubShape, "subShape", "Sub Shape", "sub shape", "dco").range (0.0f, 1.0f, 2.0f / 3.0f).unit (Unit::Percent).voiceMod());
            add (B (P::SubOctave, "subOctave", "Sub Octave", "sub oct", "dco").choice ("-1|-2", 0));
            add (B (P::NoiseLevel, "noiseLevel", "Noise Level", "noise", "dco").range (0.0f, 1.0f, 0.0f).unit (Unit::Percent).voiceMod());
            add (B (P::NoiseTone, "noiseTone", "Noise Tone", "tone", "dco").range (0.0f, 1.0f, 0.5f).unit (Unit::Percent).voiceMod());
            add (B (P::UniVoices, "uniVoices", "Unison Voices", "unison", "dco").integer (1, 8, 1).unit (Unit::Voices));
            add (B (P::UniDetune, "uniDetune", "Unison Detune", "detune", "dco").range (0.0f, 100.0f, 12.0f).pow (2.0f).unit (Unit::Cents).voiceMod());
            add (B (P::UniSpread, "uniSpread", "Unison Spread", "spread", "dco").range (0.0f, 1.0f, 0.6f).unit (Unit::Percent).voiceMod());

            // --- Filters ----------------------------------------------------------------
            add (B (P::HpfCutoff, "hpfCutoff", "High-Pass Cutoff", "hpf", "hpf").range (20.0f, 4000.0f, 20.0f).log().unit (Unit::Hz).voiceMod());
            add (B (P::Cutoff, "cutoff", "Filter Cutoff", "freq", "vcf").range (20.0f, 20000.0f, 9000.0f).log().unit (Unit::Hz).voiceMod());
            add (B (P::Reso, "reso", "Resonance", "res", "vcf").range (0.0f, 1.0f, 0.1f).unit (Unit::Percent).voiceMod());
            add (B (P::Drive, "drive", "Filter Drive", "drive", "vcf").range (0.0f, 1.0f, 0.2f).unit (Unit::Percent).voiceMod());
            add (B (P::FilterType, "filterType", "Filter Slope", "slope", "vcf").choice ("24|12", 0));
            add (B (P::FilterKey, "filterKey", "Filter Key Tracking", "key", "vcf").range (0.0f, 1.0f, 0.0f).unit (Unit::Percent));

            // --- Vibrato --------------------------------------------------------------------
            add (B (P::VibRate, "vibRate", "Vibrato Rate", "rate", "vib").range (0.1f, 20.0f, 5.5f).log().unit (Unit::Hz).voiceMod());
            add (B (P::VibDepth, "vibDepth", "Vibrato Depth", "depth", "vib").range (0.0f, 100.0f, 0.0f).pow (2.0f).unit (Unit::Cents).voiceMod());
            add (B (P::VibDelay, "vibDelay", "Vibrato Delay", "delay", "vib").range (0.0f, 5.0f, 0.0f).pow (2.0f).unit (Unit::Sec));

            // --- Envelopes --------------------------------------------------------------------
            static const char* envKeys[kNumEnvs][kEnvStride] = {
                { "env1Attack", "env1Decay", "env1Sustain", "env1Release", "env1AttackCurve", "env1DecayCurve", "env1ReleaseCurve" },
                { "env2Attack", "env2Decay", "env2Sustain", "env2Release", "env2AttackCurve", "env2DecayCurve", "env2ReleaseCurve" },
                { "env3Attack", "env3Decay", "env3Sustain", "env3Release", "env3AttackCurve", "env3DecayCurve", "env3ReleaseCurve" },
                { "env4Attack", "env4Decay", "env4Sustain", "env4Release", "env4AttackCurve", "env4DecayCurve", "env4ReleaseCurve" },
            };
            static const char* envNames[kNumEnvs][kEnvStride] = {
                { "Env 1 Attack", "Env 1 Decay", "Env 1 Sustain", "Env 1 Release", "Env 1 Attack Curve", "Env 1 Decay Curve", "Env 1 Release Curve" },
                { "Env 2 Attack", "Env 2 Decay", "Env 2 Sustain", "Env 2 Release", "Env 2 Attack Curve", "Env 2 Decay Curve", "Env 2 Release Curve" },
                { "Env 3 Attack", "Env 3 Decay", "Env 3 Sustain", "Env 3 Release", "Env 3 Attack Curve", "Env 3 Decay Curve", "Env 3 Release Curve" },
                { "Env 4 Attack", "Env 4 Decay", "Env 4 Sustain", "Env 4 Release", "Env 4 Attack Curve", "Env 4 Decay Curve", "Env 4 Release Curve" },
            };
            static const char* envGroups[kNumEnvs] = { "env1", "env2", "env3", "env4" };
            // Env 1 is the amp envelope; the others default to a filter-style shape
            const float envSustain[kNumEnvs] = { 0.8f, 0.25f, 0.5f, 0.5f };
            const float envDecay[kNumEnvs] = { 0.6f, 0.45f, 0.5f, 0.5f };
            const float envRelease[kNumEnvs] = { 0.25f, 0.35f, 0.4f, 0.4f };
            for (int e = 0; e < kNumEnvs; ++e)
            {
                const auto* k = envKeys[e];
                const auto* n = envNames[e];
                const char* g = envGroups[e];
                add (B (envParam (e, EnvField::Attack), k[0], n[0], "atk", g).range (0.001f, 20.0f, 0.002f).log().unit (Unit::Sec).voiceMod());
                add (B (envParam (e, EnvField::Decay), k[1], n[1], "dec", g).range (0.001f, 20.0f, envDecay[e]).log().unit (Unit::Sec).voiceMod());
                add (B (envParam (e, EnvField::Sustain), k[2], n[2], "sus", g).range (0.0f, 1.0f, envSustain[e]).unit (Unit::Percent).voiceMod());
                add (B (envParam (e, EnvField::Release), k[3], n[3], "rel", g).range (0.001f, 20.0f, envRelease[e]).log().unit (Unit::Sec).voiceMod());
                add (B (envParam (e, EnvField::AttackCurve), k[4], n[4], "atk curve", g).range (-1.0f, 1.0f, 0.35f));
                add (B (envParam (e, EnvField::DecayCurve), k[5], n[5], "dec curve", g).range (-1.0f, 1.0f, 0.6f));
                add (B (envParam (e, EnvField::ReleaseCurve), k[6], n[6], "rel curve", g).range (-1.0f, 1.0f, 0.6f));
            }

            // --- LFOs ---------------------------------------------------------------------------
            static const char* lfoKeys[kNumLfos][kLfoStride] = {
                { "lfo1Rate", "lfo1Sync", "lfo1Div", "lfo1Mode", "lfo1Trig", "lfo1Global", "lfo1Delay", "lfo1Phase" },
                { "lfo2Rate", "lfo2Sync", "lfo2Div", "lfo2Mode", "lfo2Trig", "lfo2Global", "lfo2Delay", "lfo2Phase" },
                { "lfo3Rate", "lfo3Sync", "lfo3Div", "lfo3Mode", "lfo3Trig", "lfo3Global", "lfo3Delay", "lfo3Phase" },
                { "lfo4Rate", "lfo4Sync", "lfo4Div", "lfo4Mode", "lfo4Trig", "lfo4Global", "lfo4Delay", "lfo4Phase" },
            };
            static const char* lfoNames[kNumLfos][kLfoStride] = {
                { "LFO 1 Rate", "LFO 1 Sync", "LFO 1 Division", "LFO 1 Mode", "LFO 1 Trigger", "LFO 1 Global", "LFO 1 Delay", "LFO 1 Phase" },
                { "LFO 2 Rate", "LFO 2 Sync", "LFO 2 Division", "LFO 2 Mode", "LFO 2 Trigger", "LFO 2 Global", "LFO 2 Delay", "LFO 2 Phase" },
                { "LFO 3 Rate", "LFO 3 Sync", "LFO 3 Division", "LFO 3 Mode", "LFO 3 Trigger", "LFO 3 Global", "LFO 3 Delay", "LFO 3 Phase" },
                { "LFO 4 Rate", "LFO 4 Sync", "LFO 4 Division", "LFO 4 Mode", "LFO 4 Trigger", "LFO 4 Global", "LFO 4 Delay", "LFO 4 Phase" },
            };
            static const char* lfoGroups[kNumLfos] = { "lfo1", "lfo2", "lfo3", "lfo4" };
            const float lfoRates[kNumLfos] = { 2.0f, 0.5f, 4.0f, 0.15f };
            for (int l = 0; l < kNumLfos; ++l)
            {
                const auto* k = lfoKeys[l];
                const auto* n = lfoNames[l];
                const char* g = lfoGroups[l];
                add (B (lfoParam (l, LfoField::Rate), k[0], n[0], "rate", g).range (0.01f, 50.0f, lfoRates[l]).log().unit (Unit::Hz).voiceMod());
                add (B (lfoParam (l, LfoField::Sync), k[1], n[1], "sync", g).toggle (false));
                add (B (lfoParam (l, LfoField::Div), k[2], n[2], "div", g).choice (kDivisions, kDiv1_4));
                add (B (lfoParam (l, LfoField::Mode), k[3], n[3], "mode", g).choice ("shape|s&h|drift", 0));
                add (B (lfoParam (l, LfoField::Trig), k[4], n[4], "trig", g).choice ("free|retrig|once", 1));
                add (B (lfoParam (l, LfoField::Global), k[5], n[5], "global", g).toggle (false));
                add (B (lfoParam (l, LfoField::Delay), k[6], n[6], "fade", g).range (0.0f, 10.0f, 0.0f).pow (2.0f).unit (Unit::Sec));
                add (B (lfoParam (l, LfoField::Phase), k[7], n[7], "phase", g).range (0.0f, 1.0f, 0.0f).unit (Unit::Percent));
            }

            // --- Macros --------------------------------------------------------------------------
            add (B (P::Macro1, "macro1", "Macro 1", "m1", "macro").range (0.0f, 1.0f, 0.0f).unit (Unit::Percent));
            add (B (P::Macro2, "macro2", "Macro 2", "m2", "macro").range (0.0f, 1.0f, 0.0f).unit (Unit::Percent));
            add (B (P::Macro3, "macro3", "Macro 3", "m3", "macro").range (0.0f, 1.0f, 0.0f).unit (Unit::Percent));
            add (B (P::Macro4, "macro4", "Macro 4", "m4", "macro").range (0.0f, 1.0f, 0.0f).unit (Unit::Percent));

            // --- Arpeggiator -----------------------------------------------------------------------
            add (B (P::ArpOn, "arpOn", "Arpeggiator", "arp", "arp").toggle (false));
            add (B (P::ArpMode, "arpMode", "Arp Mode", "mode", "arp").choice ("up|down|up-down|down-up|random|order|chord", 0));
            add (B (P::ArpOctaves, "arpOctaves", "Arp Octaves", "oct", "arp").integer (1, 4, 1).unit (Unit::Octaves));
            add (B (P::ArpRate, "arpRate", "Arp Rate", "rate", "arp").choice (kArpDivisions, 3));
            add (B (P::ArpGate, "arpGate", "Arp Gate", "gate", "arp").range (0.05f, 1.0f, 0.5f).unit (Unit::Percent));
            add (B (P::ArpSwing, "arpSwing", "Arp Swing", "swing", "arp").range (0.0f, 0.75f, 0.0f).unit (Unit::Percent));
            add (B (P::ArpLatch, "arpLatch", "Arp Latch", "hold", "arp").toggle (false));

            // --- Effects -----------------------------------------------------------------------------
            add (B (P::ChorusOn, "chorusOn", "Chorus", "chorus", "chorus").toggle (true));
            add (B (P::ChorusRate, "chorusRate", "Chorus Rate", "rate", "chorus").range (0.05f, 10.0f, 0.5f).log().unit (Unit::Hz).globalMod());
            add (B (P::ChorusDepth, "chorusDepth", "Chorus Depth", "depth", "chorus").range (0.0f, 1.0f, 0.5f).unit (Unit::Percent).globalMod());
            add (B (P::ChorusMix, "chorusMix", "Chorus Mix", "mix", "chorus").range (0.0f, 1.0f, 0.5f).unit (Unit::Percent).globalMod());

            add (B (P::DelayOn, "delayOn", "Delay", "delay", "delay").toggle (false));
            add (B (P::DelayTime, "delayTime", "Delay Time", "time", "delay").range (1.0f, 2000.0f, 375.0f).log().unit (Unit::Ms).globalMod());
            add (B (P::DelaySync, "delaySync", "Delay Sync", "sync", "delay").toggle (true));
            add (B (P::DelayDiv, "delayDiv", "Delay Division", "div", "delay").choice (kDivisions, kDiv1_8d));
            add (B (P::DelayFeedback, "delayFeedback", "Delay Feedback", "fbk", "delay").range (0.0f, 1.0f, 0.35f).unit (Unit::Percent).globalMod());
            add (B (P::DelayMix, "delayMix", "Delay Mix", "mix", "delay").range (0.0f, 1.0f, 0.25f).unit (Unit::Percent).globalMod());
            add (B (P::DelayTone, "delayTone", "Delay Tone", "tone", "delay").range (500.0f, 20000.0f, 6000.0f).log().unit (Unit::Hz).globalMod());
            add (B (P::DelayLowCut, "delayLowCut", "Delay Low Cut", "low cut", "delay").range (20.0f, 2000.0f, 80.0f).log().unit (Unit::Hz).globalMod());
            add (B (P::DelayDrive, "delayDrive", "Delay Drive", "drive", "delay").range (0.0f, 1.0f, 0.2f).unit (Unit::Percent).globalMod());
            add (B (P::DelayWow, "delayWow", "Delay Wow", "wow", "delay").range (0.0f, 1.0f, 0.15f).unit (Unit::Percent).globalMod());
            add (B (P::DelayWowRate, "delayWowRate", "Delay Wow Rate", "wow rate", "delay").range (0.05f, 8.0f, 0.6f).log().unit (Unit::Hz).globalMod());
            add (B (P::DelayPingPong, "delayPingPong", "Delay Ping-Pong", "ping-pong", "delay").toggle (true));

            add (B (P::ReverbOn, "reverbOn", "Reverb", "reverb", "reverb").toggle (false));
            add (B (P::ReverbSize, "reverbSize", "Reverb Size", "size", "reverb").range (0.0f, 1.0f, 0.6f).unit (Unit::Percent).globalMod());
            add (B (P::ReverbDecay, "reverbDecay", "Reverb Decay", "decay", "reverb").range (0.2f, 30.0f, 3.0f).log().unit (Unit::Sec).globalMod());
            add (B (P::ReverbDamp, "reverbDamp", "Reverb Damping", "damp", "reverb").range (1000.0f, 20000.0f, 7000.0f).log().unit (Unit::Hz).globalMod());
            add (B (P::ReverbPreDelay, "reverbPreDelay", "Reverb Pre-Delay", "pre", "reverb").range (0.0f, 250.0f, 10.0f).pow (2.0f).unit (Unit::Ms));
            add (B (P::ReverbMod, "reverbMod", "Reverb Modulation", "mod", "reverb").range (0.0f, 1.0f, 0.3f).unit (Unit::Percent).globalMod());
            add (B (P::ReverbLowCut, "reverbLowCut", "Reverb Low Cut", "low cut", "reverb").range (20.0f, 1000.0f, 100.0f).log().unit (Unit::Hz).globalMod());
            add (B (P::ReverbMix, "reverbMix", "Reverb Mix", "mix", "reverb").range (0.0f, 1.0f, 0.25f).unit (Unit::Percent).globalMod());

            for (size_t i = 0; i < seen.size(); ++i)
                if (! seen[i])
                    throw std::logic_error ("missing parameter spec at index " + std::to_string (i));

            return t;
        }

        void appendJsonString (std::string& out, const char* s)
        {
            out += '"';
            for (const char* c = s; *c != 0; ++c)
            {
                if (*c == '"' || *c == '\\')
                    out += '\\';
                out += *c;
            }
            out += '"';
        }

        void appendNumber (std::string& out, float v)
        {
            char buf[32];
            std::snprintf (buf, sizeof (buf), "%.9g", static_cast<double> (v));
            out += buf;
        }

        const char* kindName (Kind k)
        {
            switch (k)
            {
                case Kind::Float: return "float";
                case Kind::Int: return "int";
                case Kind::Bool: return "bool";
                case Kind::Choice: return "choice";
            }
            return "float";
        }

        const char* mappingName (Mapping m)
        {
            switch (m)
            {
                case Mapping::Linear: return "linear";
                case Mapping::Log: return "log";
                case Mapping::Pow: return "pow";
            }
            return "linear";
        }

        const char* unitName (Unit u)
        {
            switch (u)
            {
                case Unit::None: return "";
                case Unit::Percent: return "%";
                case Unit::Hz: return "hz";
                case Unit::Ms: return "ms";
                case Unit::Sec: return "s";
                case Unit::Db: return "db";
                case Unit::Semitones: return "st";
                case Unit::Cents: return "ct";
                case Unit::Bpm: return "bpm";
                case Unit::Voices: return "voices";
                case Unit::Octaves: return "oct";
            }
            return "";
        }

        const char* modScopeName (ModScope s)
        {
            switch (s)
            {
                case ModScope::None: return "none";
                case ModScope::Voice: return "voice";
                case ModScope::Global: return "global";
            }
            return "none";
        }
    } // namespace

    float ParamSpec::toPlain (float norm) const noexcept
    {
        const float n = std::clamp (norm, 0.0f, 1.0f);
        float v = min;
        switch (mapping)
        {
            case Mapping::Linear: v = min + (max - min) * n; break;
            case Mapping::Log: v = min * std::pow (max / min, n); break;
            case Mapping::Pow: v = min + (max - min) * std::pow (n, curve); break;
        }
        return isDiscrete() ? std::round (v) : v;
    }

    float ParamSpec::toNorm (float plain) const noexcept
    {
        const float v = std::clamp (plain, min, max);
        if (max <= min)
            return 0.0f;
        switch (mapping)
        {
            case Mapping::Linear: return (v - min) / (max - min);
            case Mapping::Log: return std::log (v / min) / std::log (max / min);
            case Mapping::Pow: return std::pow ((v - min) / (max - min), 1.0f / curve);
        }
        return 0.0f;
    }

    float ParamSpec::snap (float plain) const noexcept
    {
        const float v = std::clamp (plain, min, max);
        return isDiscrete() ? std::round (v) : v;
    }

    std::string ParamSpec::choiceName (int index) const
    {
        int i = 0;
        std::string current;
        for (const char* c = choices; *c != 0; ++c)
        {
            if (*c == '|')
            {
                if (i == index)
                    return current;
                current.clear();
                ++i;
            }
            else
                current += *c;
        }
        return i == index ? current : std::string {};
    }

    std::string ParamSpec::format (float plain) const
    {
        char buf[48];
        const auto v = static_cast<double> (plain);
        switch (kind)
        {
            case Kind::Bool: return plain >= 0.5f ? "on" : "off";
            case Kind::Choice: return choiceName (static_cast<int> (std::lround (plain)));
            case Kind::Int:
                std::snprintf (buf, sizeof (buf), "%d", static_cast<int> (std::lround (plain)));
                if (unit == Unit::Semitones)
                    return std::string (buf) + " st";
                if (unit == Unit::Octaves)
                    return std::string (buf) + " oct";
                return buf;
            case Kind::Float: break;
        }

        switch (unit)
        {
            case Unit::Percent: std::snprintf (buf, sizeof (buf), "%.0f%%", v * 100.0); break;
            case Unit::Hz:
                if (v >= 1000.0)
                    std::snprintf (buf, sizeof (buf), "%.2f khz", v / 1000.0);
                else if (v >= 10.0)
                    std::snprintf (buf, sizeof (buf), "%.0f hz", v);
                else
                    std::snprintf (buf, sizeof (buf), "%.2f hz", v);
                break;
            case Unit::Ms:
                std::snprintf (buf, sizeof (buf), v >= 100.0 ? "%.0f ms" : "%.1f ms", v);
                break;
            case Unit::Sec:
                if (v < 1.0)
                    std::snprintf (buf, sizeof (buf), "%.0f ms", v * 1000.0);
                else
                    std::snprintf (buf, sizeof (buf), "%.2f s", v);
                break;
            case Unit::Db: std::snprintf (buf, sizeof (buf), "%.1f db", v); break;
            case Unit::Semitones: std::snprintf (buf, sizeof (buf), "%+.1f st", v); break;
            case Unit::Cents: std::snprintf (buf, sizeof (buf), "%+.0f ct", v); break;
            case Unit::Bpm: std::snprintf (buf, sizeof (buf), "%.0f bpm", v); break;
            case Unit::None:
            case Unit::Voices:
            case Unit::Octaves:
            default: std::snprintf (buf, sizeof (buf), "%.2f", v); break;
        }
        return buf;
    }

    const std::array<ParamSpec, kNumParams>& paramSpecs()
    {
        static const auto table = buildTable();
        return table;
    }

    P paramFromKey (std::string_view key)
    {
        static const auto lookup = [] {
            std::unordered_map<std::string, P> m;
            for (const auto& s : paramSpecs())
                m.emplace (s.key, s.id);
            return m;
        }();
        const auto it = lookup.find (std::string (key));
        return it == lookup.end() ? P::Count : it->second;
    }

    std::string paramSpecsJson()
    {
        std::string out = "[";
        bool first = true;
        for (const auto& s : paramSpecs())
        {
            if (! first)
                out += ",";
            first = false;
            out += "\n  {\"key\":";
            appendJsonString (out, s.key);
            out += ",\"index\":" + std::to_string (static_cast<int> (s.id));
            out += ",\"name\":";
            appendJsonString (out, s.name);
            out += ",\"label\":";
            appendJsonString (out, s.label);
            out += ",\"group\":";
            appendJsonString (out, s.group);
            out += ",\"kind\":";
            appendJsonString (out, kindName (s.kind));
            out += ",\"min\":";
            appendNumber (out, s.min);
            out += ",\"max\":";
            appendNumber (out, s.max);
            out += ",\"def\":";
            appendNumber (out, s.def);
            out += ",\"mapping\":";
            appendJsonString (out, mappingName (s.mapping));
            out += ",\"curve\":";
            appendNumber (out, s.curve);
            out += ",\"unit\":";
            appendJsonString (out, unitName (s.unit));
            out += ",\"mod\":";
            appendJsonString (out, modScopeName (s.mod));
            out += ",\"choices\":[";
            for (int c = 0; c < s.numChoices; ++c)
            {
                if (c > 0)
                    out += ",";
                appendJsonString (out, s.choiceName (c).c_str());
            }
            out += "]}";
        }
        out += "\n]\n";
        return out;
    }

    float divisionInBeats (int choiceIndex) noexcept
    {
        constexpr int n = static_cast<int> (std::size (kDivisionBeats));
        return kDivisionBeats[std::clamp (choiceIndex, 0, n - 1)];
    }

    float arpDivisionInBeats (int choiceIndex) noexcept
    {
        constexpr int n = static_cast<int> (std::size (kArpDivisionBeats));
        return kArpDivisionBeats[std::clamp (choiceIndex, 0, n - 1)];
    }
} // namespace gs2
