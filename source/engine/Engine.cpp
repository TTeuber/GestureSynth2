#include "Engine.h"

#include "../dsp/Chorus.h"
#include "../dsp/Math.h"
#include "../dsp/Reverb.h"
#include "../dsp/TapeDelay.h"
#include "Arpeggiator.h"
#include "Voice.h"

#include <algorithm>
#include <cmath>

namespace gs2
{
    namespace
    {
        constexpr float kParamSmoothSeconds = 0.012f;
        constexpr float kControllerSmoothSeconds = 0.015f;
        constexpr int kScopeRing = 4096;
        constexpr int kMaxNoteStack = 64;
        constexpr int kMasterChannel = 1; // MPE lower zone

        struct HeldNote
        {
            int note = 0;
            int channel = 1;
            float velocity = 0.0f;
        };

        // Loudness-safe output stage: transparent below the knee, smooth above it
        inline float softClip (float x) noexcept
        {
            constexpr float knee = 0.7f;
            const float a = std::abs (x);
            if (a <= knee)
                return x;
            const float over = (a - knee) / (1.0f - knee);
            const float y = knee + (1.0f - knee) * dsp::fastTanh (over);
            return x < 0.0f ? -y : y;
        }
    } // namespace

    struct Engine::Impl
    {
        // --- Parameters ----------------------------------------------------------
        ParamSources sources {};
        std::array<float, kNumParams> plain {};      // latest host value
        std::array<float, kNumParams> targetNorm {};
        std::array<float, kNumParams> smoothNorm {};
        std::array<float, kNumParams> basePlain {};  // smoothed, unmodulated
        std::array<uint16_t, kNumParams> floatParams {};
        int numFloatParams = 0;
        bool snapParams = true;
        float paramCoeff = 0.1f;

        // --- Modulation ------------------------------------------------------------
        struct Route
        {
            Src source;
            uint16_t dest;
            float depth;
            bool sourceBipolar;
            bool bipolar;
        };
        std::array<Route, kMaxRoutings> allRoutes {}, voiceRoutes {};
        int numAllRoutes = 0, numVoiceRoutes = 0;
        std::array<uint16_t, kNumParams> allDests {}, voiceDests {};
        int numAllDests = 0, numVoiceDests = 0;
        std::array<float, kNumParams> acc {};
        std::array<float, kNumParams> globalPlain {}; // what the newest voice sees + global destinations
        std::array<float, kNumParams> liveNorm {};
        std::array<float, kNumParams> voicePlain {};  // scratch
        std::array<float, kNumSources> newestSources {};

        TripleBuffer<RoutingTable> routingIn;
        TripleBuffer<LfoTables> lfoIn;
        TripleBuffer<Telemetry> telemetryOut;
        const LfoTables* lfoTables = nullptr;

        // --- Voices ------------------------------------------------------------------
        std::array<Voice, kMaxVoices> voices;
        uint64_t noteCounter = 0;
        int newestVoice = -1;
        int voiceMode = 0;
        std::array<HeldNote, kMaxNoteStack> noteStack {};
        int stackSize = 0;
        VoiceTickInput tickInput;

        // --- Arpeggiator ------------------------------------------------------------------
        Arpeggiator arp;
        bool arpOn = false, arpLatch = false, arpRunning = false;
        double arpLocalBeat = 0.0;
        int arpSamplesToStep = 0;
        int arpSamplesToGateOff = -1;
        std::array<Arpeggiator::Key, Arpeggiator::kMaxStepNotes> arpSounding {};
        int numArpSounding = 0;
        int arpNote = -1;

        // --- Controllers ---------------------------------------------------------------
        std::array<float, 17> channelBend {}, channelPressure {}, channelSlide {};
        std::array<float, 17> smoothPressure {}, smoothSlide {};
        float globalBend = 0.0f, globalPressure = 0.0f, globalSlide = 0.0f;
        float modWheel = 0.0f, expression = 0.0f;
        float smoothGlobalPressure = 0.0f, smoothGlobalSlide = 0.0f, smoothModWheel = 0.0f, smoothExpression = 0.0f;
        bool sustainDown = false;
        float controllerCoeff = 0.1f;

        // --- Global LFOs and clocks ----------------------------------------------------
        std::array<dsp::Lfo, kNumLfos> globalLfos;
        std::array<float, kNumLfos> freeClock {};
        std::array<float, kNumLfos> lfoPhaseDisplay {};
        dsp::Random rng { 0x51A7E5u };

        // --- Timing ----------------------------------------------------------------------
        float sr = 48000.0f;
        int samplesToTick = 0;
        Transport transport;
        int blockPos = 0;
        float bpm = 120.0f;

        // --- Effects -----------------------------------------------------------------------
        dsp::Chorus chorus;
        dsp::TapeDelay delay;
        dsp::Reverb reverb;

        // --- Output ------------------------------------------------------------------------
        dsp::Ramp master;
        std::array<float, kScopeRing> scope {};
        int scopeWrite = 0;
        float peakL = 0.0f, peakR = 0.0f;
        int telemetryInterval = 400;
        int telemetryCountdown = 0;
        uint32_t telemetryCounter = 0;
        std::atomic<int> activeVoices { 0 };

        Impl()
        {
            for (int p = 0; p < kNumParams; ++p)
            {
                const auto& s = paramSpecs()[static_cast<size_t> (p)];
                plain[static_cast<size_t> (p)] = s.def;
                basePlain[static_cast<size_t> (p)] = s.def;
                globalPlain[static_cast<size_t> (p)] = s.def;
                if (s.kind == Kind::Float)
                    floatParams[static_cast<size_t> (numFloatParams++)] = static_cast<uint16_t> (p);
            }

            LfoTables defaults;
            for (int l = 0; l < kNumLfos; ++l)
                renderShape (lfoshapes::defaultFor (l), defaults.tables[static_cast<size_t> (l)]);
            lfoIn.reset (defaults);
            routingIn.reset (RoutingTable {});
            lfoTables = &lfoIn.readBuffer();
        }

        // ================================================================================
        // Parameters

        float param (P p) const noexcept { return basePlain[static_cast<size_t> (idx (p))]; }
        int paramInt (P p) const noexcept { return static_cast<int> (std::lround (param (p))); }

        void readParameters() noexcept
        {
            for (int p = 0; p < kNumParams; ++p)
            {
                const auto i = static_cast<size_t> (p);
                const auto* src = sources[i];
                const float value = src != nullptr ? src->load (std::memory_order_relaxed) : plain[i];
                if (value != plain[i] || snapParams)
                {
                    plain[i] = value;
                    const auto& s = paramSpecs()[i];
                    targetNorm[i] = s.toNorm (value);
                    if (s.kind != Kind::Float)
                    {
                        smoothNorm[i] = targetNorm[i];
                        basePlain[i] = s.snap (value);
                    }
                }
            }
            if (snapParams)
            {
                smoothNorm = targetNorm;
                for (int i = 0; i < numFloatParams; ++i)
                {
                    const auto p = floatParams[static_cast<size_t> (i)];
                    basePlain[p] = plain[p];
                }
                snapParams = false;
            }
        }

        void smoothParameters() noexcept
        {
            for (int i = 0; i < numFloatParams; ++i)
            {
                const auto p = floatParams[static_cast<size_t> (i)];
                const float d = targetNorm[p] - smoothNorm[p];
                if (d == 0.0f)
                    continue;
                if (std::abs (d) < 1.0e-5f)
                {
                    smoothNorm[p] = targetNorm[p];
                    basePlain[p] = plain[p];
                }
                else
                {
                    smoothNorm[p] += d * paramCoeff;
                    basePlain[p] = paramSpecs()[p].toPlain (smoothNorm[p]);
                }
            }
        }

        // ================================================================================
        // Modulation

        void rebuildRoutes (const RoutingTable& table) noexcept
        {
            std::array<bool, kNumParams> inAll {}, inVoice {};
            numAllRoutes = numVoiceRoutes = 0;
            for (int i = 0; i < std::min (table.count, kMaxRoutings); ++i)
            {
                const auto& r = table.routings[static_cast<size_t> (i)];
                if (r.bypassed || r.source == Src::Count || r.dest == P::Count || r.depth == 0.0f)
                    continue;
                const auto& s = spec (r.dest);
                if (! s.isModulatable() || s.kind != Kind::Float)
                    continue;
                const Route route { r.source, static_cast<uint16_t> (idx (r.dest)), r.depth, sourceInfo (r.source).bipolar, r.bipolar };
                allRoutes[static_cast<size_t> (numAllRoutes++)] = route;
                inAll[route.dest] = true;
                if (s.mod == ModScope::Voice)
                {
                    voiceRoutes[static_cast<size_t> (numVoiceRoutes++)] = route;
                    inVoice[route.dest] = true;
                }
            }
            numAllDests = numVoiceDests = 0;
            for (int p = 0; p < kNumParams; ++p)
            {
                if (inAll[static_cast<size_t> (p)])
                    allDests[static_cast<size_t> (numAllDests++)] = static_cast<uint16_t> (p);
                if (inVoice[static_cast<size_t> (p)])
                    voiceDests[static_cast<size_t> (numVoiceDests++)] = static_cast<uint16_t> (p);
            }
        }

        void evaluate (const float* src, const Route* routes, int numRoutes, const uint16_t* dests, int numDests, float* outPlain, float* outNorm) noexcept
        {
            for (int i = 0; i < numDests; ++i)
                acc[dests[i]] = smoothNorm[dests[i]];
            for (int i = 0; i < numRoutes; ++i)
            {
                const auto& r = routes[i];
                acc[r.dest] += r.depth * polarise (src[idx (r.source)], r.sourceBipolar, r.bipolar);
            }
            for (int i = 0; i < numDests; ++i)
            {
                const auto d = dests[i];
                const float n = dsp::clamp01 (acc[d]);
                outPlain[d] = paramSpecs()[d].toPlain (n);
                if (outNorm != nullptr)
                    outNorm[d] = n;
            }
        }

        void globalSources (float* src) const noexcept
        {
            src[idx (Src::ModWheel)] = smoothModWheel;
            src[idx (Src::PitchBend)] = isMpe() ? channelBend[kMasterChannel] : globalBend;
            src[idx (Src::Expression)] = smoothExpression;
            for (int m = 0; m < kNumMacros; ++m)
                src[idx (Src::Macro1) + m] = smoothNorm[static_cast<size_t> (idx (macroParam (m)))];
        }

        void voiceSources (const Voice& v, float* src) const noexcept
        {
            for (int e = 0; e < kNumEnvs; ++e)
                src[idx (Src::Env1) + e] = v.envValue (e);
            for (int l = 0; l < kNumLfos; ++l)
                src[idx (Src::Lfo1) + l] = v.lfoValue (l);
            src[idx (Src::Velocity)] = v.velocity;
            src[idx (Src::Key)] = v.key;
            src[idx (Src::Random)] = v.random;
            const auto ch = static_cast<size_t> (std::clamp (v.channel, 1, 16));
            if (isMpe() && v.channel != kMasterChannel)
            {
                src[idx (Src::Pressure)] = std::max (smoothPressure[ch], v.polyPressure);
                src[idx (Src::Slide)] = smoothSlide[ch];
            }
            else
            {
                src[idx (Src::Pressure)] = std::max (smoothGlobalPressure, v.polyPressure);
                src[idx (Src::Slide)] = smoothGlobalSlide;
            }
            globalSources (src);
        }

        void restSources (float* src) const noexcept
        {
            std::fill (src, src + kNumSources, 0.0f);
            for (int l = 0; l < kNumLfos; ++l)
                src[idx (Src::Lfo1) + l] = globalLfos[static_cast<size_t> (l)].getValue();
            src[idx (Src::Pressure)] = smoothGlobalPressure;
            src[idx (Src::Slide)] = smoothGlobalSlide;
            globalSources (src);
        }

        // ================================================================================
        // Control tick

        bool isMpe() const noexcept { return basePlain[static_cast<size_t> (idx (P::MpeOn))] >= 0.5f; }

        float bendFor (const Voice& v) const noexcept
        {
            const float range = param (P::BendRange);
            if (! isMpe())
                return globalBend * range;
            const float masterBend = channelBend[kMasterChannel] * range;
            if (v.channel == kMasterChannel)
                return masterBend;
            return masterBend + channelBend[static_cast<size_t> (std::clamp (v.channel, 1, 16))] * param (P::MpeBendRange);
        }

        double ppqNow() const noexcept
        {
            return transport.ppqAtBlockStart + static_cast<double> (blockPos) / static_cast<double> (sr) * static_cast<double> (bpm) / 60.0;
        }

        void smoothControllers() noexcept
        {
            const float c = controllerCoeff;
            for (size_t ch = 1; ch <= 16; ++ch)
            {
                smoothPressure[ch] += (channelPressure[ch] - smoothPressure[ch]) * c;
                smoothSlide[ch] += (channelSlide[ch] - smoothSlide[ch]) * c;
            }
            smoothGlobalPressure += (globalPressure - smoothGlobalPressure) * c;
            smoothGlobalSlide += (globalSlide - smoothGlobalSlide) * c;
            smoothModWheel += (modWheel - smoothModWheel) * c;
            smoothExpression += (expression - smoothExpression) * c;
        }

        void controlTick (int n) noexcept
        {
            smoothParameters();
            smoothControllers();

            // Global evaluation: every modulated destination, as the newest voice sees it.
            // This drives global destinations (master, effects) and the UI's live values.
            if (newestVoice >= 0)
                voiceSources (voices[static_cast<size_t> (newestVoice)], newestSources.data());
            else
                restSources (newestSources.data());
            globalPlain = basePlain;
            liveNorm = smoothNorm;
            evaluate (newestSources.data(), allRoutes.data(), numAllRoutes, allDests.data(), numAllDests, globalPlain.data(), liveNorm.data());

            // LFO clocks, tempo sync and global LFOs
            const double ppq = ppqNow();
            const bool hostLocked = transport.hostPlaying && transport.hostHasTempo;
            tickInput.lfoTables = lfoTables;
            tickInput.drift = param (P::Drift);
            for (int l = 0; l < kNumLfos; ++l)
            {
                const auto li = static_cast<size_t> (l);
                const bool synced = paramInt (lfoParam (l, LfoField::Sync)) != 0;
                const float beats = divisionInBeats (paramInt (lfoParam (l, LfoField::Div)));
                const float hz = synced ? bpm / 60.0f / beats : globalPlain[static_cast<size_t> (idx (lfoParam (l, LfoField::Rate)))];
                float force = -1.0f;
                if (synced && hostLocked)
                    force = static_cast<float> (ppq / static_cast<double> (beats) - std::floor (ppq / static_cast<double> (beats)));
                freeClock[li] = force >= 0.0f ? force : dsp::wrap01 (freeClock[li] + hz * static_cast<float> (n) / sr);

                tickInput.lfoHz[li] = synced ? hz : 0.0f;
                tickInput.lfoForcePhase[li] = force;
                tickInput.lfoGlobal[li] = paramInt (lfoParam (l, LfoField::Global)) != 0;

                const float offset = param (lfoParam (l, LfoField::Phase));
                if (tickInput.lfoGlobal[li])
                {
                    dsp::Lfo::Settings st;
                    st.hz = hz;
                    st.mode = static_cast<dsp::Lfo::Mode> (paramInt (lfoParam (l, LfoField::Mode)));
                    st.trig = static_cast<dsp::Lfo::Trig> (paramInt (lfoParam (l, LfoField::Trig)));
                    st.phaseOffset = offset;
                    st.fadeSeconds = param (lfoParam (l, LfoField::Delay));
                    st.table = lfoTables->tables[li].data();
                    st.forcePhase = st.trig == dsp::Lfo::Trig::Free ? freeClock[li] : -1.0f;
                    tickInput.globalLfoValue[li] = globalLfos[li].advance (st, n, rng);
                    lfoPhaseDisplay[li] = globalLfos[li].getDisplayPhase (offset);
                }
                else if (newestVoice >= 0)
                    lfoPhaseDisplay[li] = voices[static_cast<size_t> (newestVoice)].lfoPhase (l);
                else
                    lfoPhaseDisplay[li] = dsp::wrap01 (freeClock[li] + offset);
            }

            // Voices
            float src[kNumSources];
            int active = 0;
            for (auto& v : voices)
            {
                if (! v.isActive())
                    continue;
                ++active;
                tickVoice (v, src, n);
            }
            activeVoices.store (active, std::memory_order_relaxed);

            updateEffects (n);
            master.set (dsp::dbToGain (globalPlain[static_cast<size_t> (idx (P::Master))]), n);
        }

        float global (P p) const noexcept { return globalPlain[static_cast<size_t> (idx (p))]; }
        bool globalOn (P p) const noexcept { return global (p) >= 0.5f; }

        void updateEffects (int n) noexcept
        {
            dsp::Chorus::Settings c;
            c.on = globalOn (P::ChorusOn);
            c.rate = global (P::ChorusRate);
            c.depth = global (P::ChorusDepth);
            c.mix = global (P::ChorusMix);
            chorus.set (c, n);

            dsp::TapeDelay::Settings d;
            d.on = globalOn (P::DelayOn);
            d.seconds = globalOn (P::DelaySync) ? divisionInBeats (static_cast<int> (std::lround (global (P::DelayDiv)))) * 60.0f / std::max (1.0f, bpm)
                                                 : global (P::DelayTime) * 0.001f;
            d.seconds = std::min (d.seconds, dsp::TapeDelay::kMaxSeconds);
            d.feedback = global (P::DelayFeedback);
            d.mix = global (P::DelayMix);
            d.toneHz = global (P::DelayTone);
            d.lowCutHz = global (P::DelayLowCut);
            d.drive = global (P::DelayDrive);
            d.wow = global (P::DelayWow);
            d.wowRate = global (P::DelayWowRate);
            d.pingPong = globalOn (P::DelayPingPong);
            delay.set (d, n);

            dsp::Reverb::Settings r;
            r.on = globalOn (P::ReverbOn);
            r.size = global (P::ReverbSize);
            r.decay = global (P::ReverbDecay);
            r.dampHz = global (P::ReverbDamp);
            r.preDelayMs = global (P::ReverbPreDelay);
            r.mod = global (P::ReverbMod);
            r.lowCutHz = global (P::ReverbLowCut);
            r.mix = global (P::ReverbMix);
            reverb.set (r, n);
        }

        void tickVoice (Voice& v, float* src, int n) noexcept
        {
            voiceSources (v, src);
            voicePlain = basePlain;
            evaluate (src, voiceRoutes.data(), numVoiceRoutes, voiceDests.data(), numVoiceDests, voicePlain.data(), nullptr);
            tickInput.bendSemitones = bendFor (v);
            v.tick (voicePlain.data(), tickInput, n);
        }

        // ================================================================================
        // Notes

        int polyphony() const noexcept { return std::clamp (paramInt (P::Polyphony), 1, kMaxVoices); }

        bool anyKeyHeld() const noexcept
        {
            for (const auto& v : voices)
                if (v.held)
                    return true;
            return false;
        }

        int findVoiceForNote (int note, int channel) const noexcept
        {
            // The same key again reuses its voice, so repeated notes don't stack up
            for (size_t i = 0; i < voices.size(); ++i)
            {
                const auto& v = voices[i];
                if (v.isActive() && v.note == note && (! isMpe() || v.channel == channel))
                    return static_cast<int> (i);
            }

            int active = 0;
            for (const auto& v : voices)
                active += v.isActive() ? 1 : 0;

            if (active < polyphony())
            {
                // A free voice: the one silent the longest, so release tails ring out
                int best = -1;
                for (size_t i = 0; i < voices.size(); ++i)
                    if (! voices[i].isActive() && (best < 0 || voices[i].startOrder < voices[static_cast<size_t> (best)].startOrder))
                        best = static_cast<int> (i);
                if (best >= 0)
                    return best;
            }

            // Steal: the oldest released voice, then the oldest sustained one, then the oldest held one
            auto oldest = [this] (auto&& predicate) {
                int best = -1;
                for (size_t i = 0; i < voices.size(); ++i)
                {
                    const auto& v = voices[i];
                    if (v.isActive() && predicate (v) && (best < 0 || v.startOrder < voices[static_cast<size_t> (best)].startOrder))
                        best = static_cast<int> (i);
                }
                return best;
            };
            int pick = oldest ([] (const Voice& v) { return ! v.held && ! v.sustained; });
            if (pick < 0)
                pick = oldest ([] (const Voice& v) { return v.sustained; });
            if (pick < 0)
                pick = oldest ([] (const Voice&) { return true; });
            return std::max (0, pick);
        }

        void startVoice (int index, int note, int channel, float velocity, bool retrigger) noexcept
        {
            auto& v = voices[static_cast<size_t> (index)];
            const bool wasSilent = ! v.isActive();
            const bool othersHeld = anyKeyHeld();

            NoteStart ns;
            ns.note = note;
            ns.channel = channel;
            ns.velocity = dsp::bendCurve (dsp::clamp01 (velocity), param (P::VelCurve));
            ns.random = rng.nextBipolar();
            ns.retrigger = retrigger;
            for (int l = 0; l < kNumLfos; ++l)
            {
                const auto trig = paramInt (lfoParam (l, LfoField::Trig));
                ns.lfoStartPhase[static_cast<size_t> (l)] = trig == 0 ? freeClock[static_cast<size_t> (l)] : 0.0f;
            }
            v.key = dsp::bendCurve (static_cast<float> (note) / 127.0f, param (P::KeyCurve)) * 2.0f - 1.0f;
            v.start (ns);
            v.startOrder = ++noteCounter;
            newestVoice = index;

            // Global LFOs restart with a new phrase (a note when no other key is down)
            if (retrigger && ! othersHeld)
            {
                for (int l = 0; l < kNumLfos; ++l)
                {
                    auto& lfo = globalLfos[static_cast<size_t> (l)];
                    if (paramInt (lfoParam (l, LfoField::Trig)) != 0)
                        lfo.restart (0.0f, rng);
                    lfo.restartFade();
                }
            }

            // A voice starting from silence begins exactly on time: run a partial
            // tick up to the next grid point. Retriggered voices wait for the grid.
            if (wasSilent && samplesToTick > 0)
            {
                float src[kNumSources];
                tickVoice (v, src, samplesToTick);
            }
        }

        void releaseVoice (Voice& v, bool ignoreSustain = false) noexcept
        {
            if (sustainDown && ! ignoreSustain)
            {
                v.held = false;
                v.sustained = true;
            }
            else
            {
                v.release();
            }
            v.releaseOrder = ++noteCounter;
        }

        void noteOnDirect (int channel, int note, float velocity) noexcept
        {
            if (voiceMode == 0)
            {
                startVoice (findVoiceForNote (note, channel), note, channel, velocity, true);
                return;
            }

            // Mono / legato: last-note priority on voice 0
            removeFromStack (note, channel);
            if (stackSize == kMaxNoteStack)
            {
                std::move (noteStack.begin() + 1, noteStack.end(), noteStack.begin());
                --stackSize;
            }
            noteStack[static_cast<size_t> (stackSize++)] = { note, channel, velocity };
            const bool legato = voiceMode == 2 && voices[0].held;
            startVoice (0, note, channel, velocity, ! legato);
        }

        void noteOffDirect (int channel, int note, bool ignoreSustain = false) noexcept
        {
            if (voiceMode == 0)
            {
                for (auto& v : voices)
                    if (v.held && v.note == note && (! isMpe() || v.channel == channel))
                        releaseVoice (v, ignoreSustain);
                return;
            }

            const bool wasTop = stackSize > 0 && noteStack[static_cast<size_t> (stackSize - 1)].note == note;
            removeFromStack (note, channel);
            auto& v = voices[0];
            if (! wasTop || ! v.held)
                return;
            if (stackSize > 0)
            {
                // Fall back to the previous held key, legato
                const auto& prev = noteStack[static_cast<size_t> (stackSize - 1)];
                startVoice (0, prev.note, prev.channel, prev.velocity, false);
            }
            else
            {
                releaseVoice (v, ignoreSustain);
            }
        }

        void removeFromStack (int note, int channel) noexcept
        {
            int w = 0;
            for (int r = 0; r < stackSize; ++r)
            {
                const auto& h = noteStack[static_cast<size_t> (r)];
                if (h.note == note && (! isMpe() || h.channel == channel))
                    continue;
                noteStack[static_cast<size_t> (w++)] = h;
            }
            stackSize = w;
        }

        void releaseAll() noexcept
        {
            stackSize = 0;
            for (auto& v : voices)
                if (v.isActive())
                    v.release();
        }

        void setSustain (bool down) noexcept
        {
            sustainDown = down;
            if (down)
                return;
            for (auto& v : voices)
                if (v.sustained)
                    v.release();
            if (arpOn)
            {
                arp.releaseHeld (arpLatch, false);
                if (! arp.hasNotes())
                    stopArp();
            }
        }

        // ================================================================================
        // Arpeggiator

        bool arpHostLocked() const noexcept { return transport.hostPlaying && transport.hostHasTempo; }
        double arpBeatNow() const noexcept { return arpHostLocked() ? ppqNow() : arpLocalBeat; }
        double samplesPerBeat() const noexcept { return static_cast<double> (sr) * 60.0 / static_cast<double> (std::max (1.0f, bpm)); }

        // Next step boundary after `beat`. Swing lengthens the first step of each pair.
        double nextArpBoundary (double beat) const noexcept
        {
            const double step = arpDivisionInBeats (paramInt (P::ArpRate));
            const double pair = 2.0 * step;
            const double first = pair * (0.5 + static_cast<double> (param (P::ArpSwing)) / 3.0);
            const double base = std::floor (beat / pair) * pair;
            const double eps = step * 1.0e-3;
            if (beat + eps < base + first)
                return base + first;
            return base + pair;
        }

        void keyDownArp (int channel, int note, float velocity) noexcept
        {
            arp.keyDown (note, channel, velocity, arpLatch);
            if (! arpRunning)
            {
                arpRunning = true;
                arp.restart();
                arpLocalBeat = 0.0;
                arpSamplesToStep = 0; // play the first note right away
                arpSamplesToGateOff = -1;
            }
        }

        void keyUpArp (int channel, int note) noexcept
        {
            arp.keyUp (note, channel, arpLatch, sustainDown);
            if (! arp.hasNotes())
                stopArp();
        }

        void releaseArpNotes() noexcept
        {
            for (int i = 0; i < numArpSounding; ++i)
                noteOffDirect (arpSounding[static_cast<size_t> (i)].channel, arpSounding[static_cast<size_t> (i)].note, true);
            numArpSounding = 0;
        }

        void stopArp() noexcept
        {
            releaseArpNotes();
            arpRunning = false;
            arpNote = -1;
        }

        void arpStep() noexcept
        {
            releaseArpNotes();
            numArpSounding = arp.nextStep (static_cast<Arpeggiator::Mode> (paramInt (P::ArpMode)), paramInt (P::ArpOctaves), rng, arpSounding.data());
            for (int i = 0; i < numArpSounding; ++i)
            {
                const auto& k = arpSounding[static_cast<size_t> (i)];
                noteOnDirect (k.channel, k.note, k.velocity);
            }
            arpNote = numArpSounding > 0 ? arpSounding[0].note : -1;

            const double beat = arpBeatNow();
            const double samples = (nextArpBoundary (beat) - beat) * samplesPerBeat();
            arpSamplesToStep = std::max (1, static_cast<int> (std::ceil (samples)));
            const float gate = param (P::ArpGate);
            arpSamplesToGateOff = gate >= 0.999f ? -1 : std::max (1, static_cast<int> (static_cast<float> (arpSamplesToStep) * gate));
        }

        void handleArpEvents() noexcept
        {
            if (! arpRunning)
                return;
            if (arpSamplesToGateOff == 0)
            {
                releaseArpNotes();
                arpSamplesToGateOff = -1;
            }
            if (arpSamplesToStep == 0)
                arpStep();
        }

        // Called at block start: follow the arp on/off and latch switches
        void updateArpSwitches() noexcept
        {
            const bool on = paramInt (P::ArpOn) != 0;
            const bool latch = paramInt (P::ArpLatch) != 0;
            if (on != arpOn)
            {
                arpOn = on;
                if (on)
                {
                    // Hand the keys that are down over to the arpeggiator
                    std::array<Arpeggiator::Key, Arpeggiator::kMaxKeys> down {};
                    int count = 0;
                    if (voiceMode == 0)
                    {
                        for (const auto& v : voices)
                            if (v.held && count < Arpeggiator::kMaxKeys)
                                down[static_cast<size_t> (count++)] = { v.note, v.channel, v.velocity, 0, true, false };
                    }
                    else
                    {
                        for (int i = 0; i < stackSize && count < Arpeggiator::kMaxKeys; ++i)
                        {
                            const auto& h = noteStack[static_cast<size_t> (i)];
                            down[static_cast<size_t> (count++)] = { h.note, h.channel, h.velocity, 0, true, false };
                        }
                    }
                    releaseAll();
                    arp.clear();
                    for (int i = 0; i < count; ++i)
                        keyDownArp (down[static_cast<size_t> (i)].channel, down[static_cast<size_t> (i)].note, down[static_cast<size_t> (i)].velocity);
                }
                else
                {
                    // Keys still down keep sounding as normal notes
                    stopArp();
                    for (int i = 0; i < arp.size(); ++i)
                        if (arp.key (i).down)
                            noteOnDirect (arp.key (i).channel, arp.key (i).note, arp.key (i).velocity);
                    arp.clear();
                }
            }
            if (latch != arpLatch)
            {
                arpLatch = latch;
                if (! latch && arpOn)
                {
                    arp.releaseHeld (false, sustainDown);
                    if (! arp.hasNotes())
                        stopArp();
                }
            }
        }

        // ================================================================================
        // Output

        void renderSegment (float* left, float* right, int n) noexcept
        {
            std::fill (left, left + n, 0.0f);
            std::fill (right, right + n, 0.0f);
            for (auto& v : voices)
                if (v.isAudible())
                    v.render (left, right, n);

            chorus.process (left, right, n);
            delay.process (left, right, n);
            reverb.process (left, right, n);

            for (int i = 0; i < n; ++i)
            {
                const float g = master.next();
                const float l = softClip (left[i] * g);
                const float r = softClip (right[i] * g);
                left[i] = l;
                right[i] = r;
                peakL = std::max (peakL, std::abs (l));
                peakR = std::max (peakR, std::abs (r));
                scope[static_cast<size_t> (scopeWrite)] = 0.5f * (l + r);
                scopeWrite = (scopeWrite + 1) & (kScopeRing - 1);
            }
        }

        void publishTelemetry() noexcept
        {
            auto& t = telemetryOut.writeBuffer();
            t.counter = ++telemetryCounter;
            t.liveNorm = liveNorm;
            t.source = newestSources;
            t.lfoPhase = lfoPhaseDisplay;
            int active = 0;
            for (size_t i = 0; i < voices.size(); ++i)
            {
                const auto& v = voices[i];
                auto& vt = t.voices[i];
                const bool on = v.isActive();
                active += on ? 1 : 0;
                vt.note = static_cast<int8_t> (v.note);
                vt.active = on ? 1 : 0;
                vt.held = (v.held || v.sustained) ? 1 : 0;
                vt.level = on ? v.level() : 0.0f;
                vt.pitchHz = v.pitchHz();
                for (int e = 0; e < kNumEnvs; ++e)
                {
                    const auto& env = v.env (e);
                    vt.env[static_cast<size_t> (e)] = { static_cast<float> (env.getStage()), env.getProgress(), env.getValue() };
                }
                for (int l = 0; l < kNumLfos; ++l)
                    vt.lfoPhase[static_cast<size_t> (l)] = tickInput.lfoGlobal[static_cast<size_t> (l)] ? lfoPhaseDisplay[static_cast<size_t> (l)] : v.lfoPhase (l);
            }
            t.newestVoice = newestVoice;
            t.activeVoices = active;
            t.scopeHz = newestVoice >= 0 ? voices[static_cast<size_t> (newestVoice)].pitchHz() : 0.0f;

            // Scope: the latest kScopeSize samples, ending on a rising zero crossing so the trace stands still
            int end = scopeWrite;
            const int searchLimit = std::min (kScopeRing - kScopeSize - 1, t.scopeHz > 1.0f ? static_cast<int> (sr / t.scopeHz) + 2 : 0);
            for (int back = 1; back < searchLimit; ++back)
            {
                const int i = (scopeWrite - back + kScopeRing) & (kScopeRing - 1);
                const int j = (i - 1 + kScopeRing) & (kScopeRing - 1);
                if (scope[static_cast<size_t> (j)] < 0.0f && scope[static_cast<size_t> (i)] >= 0.0f)
                {
                    end = i;
                    break;
                }
            }
            for (int k = 0; k < kScopeSize; ++k)
                t.scope[static_cast<size_t> (k)] = scope[static_cast<size_t> ((end - kScopeSize + k + kScopeRing) & (kScopeRing - 1))];

            t.peak = { peakL, peakR };
            peakL = peakR = 0.0f;
            t.bpm = bpm;
            t.arpNote = arpRunning ? arpNote : -1;
            telemetryOut.publish();
        }

        void resetState() noexcept
        {
            for (auto& v : voices)
                v.reset();
            stackSize = 0;
            newestVoice = -1;
            channelBend = {};
            channelPressure = {};
            channelSlide = {};
            smoothPressure = {};
            smoothSlide = {};
            globalBend = globalPressure = globalSlide = 0.0f;
            modWheel = expression = 0.0f;
            smoothGlobalPressure = smoothGlobalSlide = smoothModWheel = smoothExpression = 0.0f;
            sustainDown = false;
            arp.clear();
            arpRunning = false;
            numArpSounding = 0;
            arpNote = -1;
            freeClock = {};
            scope = {};
            chorus.reset();
            delay.reset();
            reverb.reset();
            samplesToTick = 0;
            snapParams = true;
            master.snap (0.0f);
        }
    };

    // ====================================================================================

    Engine::Engine() : impl (std::make_unique<Impl>()) {}
    Engine::~Engine() = default;

    void Engine::setParameterSources (const ParamSources& sources) { impl->sources = sources; }

    void Engine::prepare (double sampleRate, int maxBlockSize)
    {
        auto& d = *impl;
        (void) maxBlockSize; // everything renders in fixed control-rate chunks
        d.sr = static_cast<float> (sampleRate);
        d.paramCoeff = dsp::onePoleCoeff (kParamSmoothSeconds, d.sr, static_cast<float> (kControlInterval));
        d.controllerCoeff = dsp::onePoleCoeff (kControllerSmoothSeconds, d.sr, static_cast<float> (kControlInterval));
        d.telemetryInterval = static_cast<int> (d.sr / 120.0f);
        for (size_t i = 0; i < d.voices.size(); ++i)
            d.voices[i].prepare (d.sr, 0x9E3779B9u * static_cast<uint32_t> (i + 1));
        for (auto& l : d.globalLfos)
            l.prepare (d.sr);
        d.chorus.prepare (d.sr);
        d.delay.prepare (d.sr);
        d.reverb.prepare (d.sr);
        d.resetState();

        // Pick up the current parameter values so MIDI arriving before the first block behaves
        d.readParameters();
        d.voiceMode = d.paramInt (P::VoiceMode);
        d.arpOn = d.paramInt (P::ArpOn) != 0;
        d.arpLatch = d.paramInt (P::ArpLatch) != 0;
        d.master.snap (dsp::dbToGain (d.param (P::Master)));
    }

    void Engine::reset() { impl->resetState(); }

    void Engine::beginBlock (const Transport& transport, int)
    {
        auto& d = *impl;
        d.transport = transport;
        d.blockPos = 0;

        if (d.routingIn.fetch())
            d.rebuildRoutes (d.routingIn.readBuffer());
        if (d.lfoIn.fetch())
            d.lfoTables = &d.lfoIn.readBuffer();

        const bool first = d.snapParams;
        d.readParameters(); // clears snapParams
        d.bpm = transport.hostHasTempo ? static_cast<float> (transport.bpm) : d.param (P::Tempo);

        const int mode = d.paramInt (P::VoiceMode);
        if (mode != d.voiceMode)
        {
            d.voiceMode = mode;
            if (! first)
                d.releaseAll();
        }
        d.updateArpSwitches();
        if (first)
            d.master.snap (dsp::dbToGain (d.param (P::Master)));
    }

    void Engine::render (float* left, float* right, int numSamples)
    {
        auto& d = *impl;
        int pos = 0;
        const double beatsPerSample = static_cast<double> (d.bpm) / 60.0 / static_cast<double> (d.sr);
        while (pos < numSamples)
        {
            d.handleArpEvents();
            if (d.samplesToTick == 0)
            {
                d.controlTick (kControlInterval);
                d.samplesToTick = kControlInterval;
            }
            int n = std::min (numSamples - pos, d.samplesToTick);
            if (d.arpRunning)
            {
                n = std::min (n, d.arpSamplesToStep);
                if (d.arpSamplesToGateOff > 0)
                    n = std::min (n, d.arpSamplesToGateOff);
            }
            d.renderSegment (left + pos, right + pos, n);
            d.samplesToTick -= n;
            d.blockPos += n;
            pos += n;
            if (d.arpRunning)
            {
                d.arpSamplesToStep -= n;
                if (d.arpSamplesToGateOff > 0)
                    d.arpSamplesToGateOff -= n;
                d.arpLocalBeat += static_cast<double> (n) * beatsPerSample;
            }
        }
    }

    void Engine::endBlock()
    {
        auto& d = *impl;
        d.telemetryCountdown -= d.blockPos;
        if (d.telemetryCountdown <= 0)
        {
            d.publishTelemetry();
            d.telemetryCountdown += d.telemetryInterval;
            if (d.telemetryCountdown <= 0)
                d.telemetryCountdown = d.telemetryInterval;
        }
    }

    void Engine::noteOn (int channel, int note, float velocity)
    {
        if (velocity <= 0.0f)
        {
            noteOff (channel, note, 0.0f);
            return;
        }
        note = std::clamp (note, 0, 127);
        if (impl->arpOn)
            impl->keyDownArp (channel, note, velocity);
        else
            impl->noteOnDirect (channel, note, velocity);
    }

    void Engine::noteOff (int channel, int note, float)
    {
        if (impl->arpOn)
            impl->keyUpArp (channel, note);
        else
            impl->noteOffDirect (channel, note);
    }

    void Engine::pitchBend (int channel, float value)
    {
        auto& d = *impl;
        value = std::clamp (value, -1.0f, 1.0f);
        if (d.isMpe())
            d.channelBend[static_cast<size_t> (std::clamp (channel, 1, 16))] = value;
        else
            d.globalBend = value;
    }

    void Engine::controller (int channel, int number, float value)
    {
        auto& d = *impl;
        switch (number)
        {
            case 1: d.modWheel = value; break;
            case 11: d.expression = value; break;
            case 64: d.setSustain (value >= 0.5f); break;
            case 74:
                if (d.isMpe() && channel != kMasterChannel)
                    d.channelSlide[static_cast<size_t> (std::clamp (channel, 1, 16))] = value;
                else
                    d.globalSlide = value;
                break;
            case 120: allSoundOff(); break;
            case 123: allNotesOff(); break;
            default: break;
        }
    }

    void Engine::channelPressure (int channel, float value)
    {
        auto& d = *impl;
        if (d.isMpe() && channel != kMasterChannel)
            d.channelPressure[static_cast<size_t> (std::clamp (channel, 1, 16))] = value;
        else
            d.globalPressure = value;
    }

    void Engine::polyPressure (int channel, int note, float value)
    {
        auto& d = *impl;
        for (auto& v : d.voices)
            if (v.isActive() && v.note == note && (! d.isMpe() || v.channel == channel))
                v.polyPressure = value;
    }

    void Engine::allNotesOff()
    {
        impl->sustainDown = false;
        impl->arp.clear();
        impl->stopArp();
        impl->releaseAll();
    }

    void Engine::allSoundOff()
    {
        auto& d = *impl;
        d.arp.clear();
        d.stopArp();
        d.stackSize = 0;
        for (auto& v : d.voices)
            v.kill();
    }

    TripleBuffer<RoutingTable>& Engine::routingInput() noexcept { return impl->routingIn; }
    TripleBuffer<LfoTables>& Engine::lfoTableInput() noexcept { return impl->lfoIn; }
    TripleBuffer<Telemetry>& Engine::telemetryOutput() noexcept { return impl->telemetryOut; }
    int Engine::getActiveVoiceCount() const noexcept { return impl->activeVoices.load (std::memory_order_relaxed); }
} // namespace gs2
