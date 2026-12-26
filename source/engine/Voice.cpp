#include "Voice.h"

#include <cmath>

namespace gs2
{
    namespace
    {
        constexpr float kVoiceGain = 0.5f;
        constexpr float kHpfDamping = 1.5f; // gentle, no resonance

        float v (const float* vp, P p) noexcept { return vp[idx (p)]; }
        int vi (const float* vp, P p) noexcept { return static_cast<int> (std::lround (vp[idx (p)])); }
    } // namespace

    void Voice::prepare (float sampleRate, uint32_t seed) noexcept
    {
        sr = sampleRate;
        rng = dsp::Random (seed);
        dco.prepare (sampleRate);
        noise.prepare (sampleRate);
        for (auto& e : envs)
            e.prepare (sampleRate);
        for (auto& l : lfos)
            l.prepare (sampleRate);
        for (auto& w : pitchWander)
            w.randomise (rng);
        cutoffWander.randomise (rng);
        reset();
    }

    void Voice::reset() noexcept
    {
        kill();
        hasPlayed = false;
        note = -1;
    }

    void Voice::kill() noexcept
    {
        for (auto& e : envs)
            e.kill();
        for (auto& f : hpf)
            f.reset();
        for (auto& f : ladder)
            f.reset();
        for (auto& f : svf)
            f.reset();
        lfoOut = {};
        held = sustained = false;
        ampLevel = 0.0f;
        gainL.snap (0.0f);
        gainR.snap (0.0f);
        fresh = true;
    }

    void Voice::start (const NoteStart& s) noexcept
    {
        const bool wasSilent = ! isActive();

        note = s.note;
        channel = s.channel;
        velocity = s.velocity;
        held = true;
        sustained = false;
        targetNote = static_cast<float> (s.note);
        if (! hasPlayed)
            currentNote = targetNote;
        hasPlayed = true;

        if (! s.retrigger)
            return; // legato: the envelopes and LFOs carry on

        random = s.random;
        polyPressure = 0.0f;
        noteDrift = rng.nextBipolar();
        sinceStart = 0.0f;
        for (auto& e : envs)
            e.trigger();
        for (size_t l = 0; l < lfos.size(); ++l)
            lfos[l].restart (s.lfoStartPhase[l], rng);

        if (wasSilent)
        {
            for (auto& f : hpf)
                f.reset();
            for (auto& f : ladder)
                f.reset();
            for (auto& f : svf)
                f.reset();
            fresh = true;
        }
    }

    void Voice::release() noexcept
    {
        held = false;
        sustained = false;
        for (auto& e : envs)
            e.release();
    }

    void Voice::updateFilterMode (int type) noexcept
    {
        if (type == filterType)
            return;
        filterType = type;
        // Start the newly selected filter from rest rather than from stale state
        for (auto& f : ladder)
            f.reset();
        for (auto& f : svf)
            f.reset();
    }

    void Voice::tick (const float* vp, const VoiceTickInput& in, int n) noexcept
    {
        const float dtSeconds = static_cast<float> (n) / sr;

        // --- Envelopes ---------------------------------------------------------
        for (int e = 0; e < kNumEnvs; ++e)
        {
            dsp::Envelope::Params p;
            p.attack = v (vp, envParam (e, EnvField::Attack));
            p.decay = v (vp, envParam (e, EnvField::Decay));
            p.sustain = v (vp, envParam (e, EnvField::Sustain));
            p.release = v (vp, envParam (e, EnvField::Release));
            p.attackCurve = v (vp, envParam (e, EnvField::AttackCurve));
            p.decayCurve = v (vp, envParam (e, EnvField::DecayCurve));
            p.releaseCurve = v (vp, envParam (e, EnvField::ReleaseCurve));
            envs[static_cast<size_t> (e)].advance (p, n);
        }

        // --- LFOs --------------------------------------------------------------
        for (int l = 0; l < kNumLfos; ++l)
        {
            const auto li = static_cast<size_t> (l);
            const float phaseOffset = v (vp, lfoParam (l, LfoField::Phase));
            if (in.lfoGlobal[li])
            {
                lfoOut[li] = in.globalLfoValue[li];
                continue;
            }
            dsp::Lfo::Settings st;
            st.hz = in.lfoHz[li] > 0.0f ? in.lfoHz[li] : v (vp, lfoParam (l, LfoField::Rate));
            st.mode = static_cast<dsp::Lfo::Mode> (vi (vp, lfoParam (l, LfoField::Mode)));
            st.trig = static_cast<dsp::Lfo::Trig> (vi (vp, lfoParam (l, LfoField::Trig)));
            st.phaseOffset = phaseOffset;
            st.fadeSeconds = v (vp, lfoParam (l, LfoField::Delay));
            st.table = in.lfoTables != nullptr ? in.lfoTables->tables[li].data() : nullptr;
            st.forcePhase = st.trig == dsp::Lfo::Trig::Free ? in.lfoForcePhase[li] : -1.0f;
            lfoOut[li] = lfos[li].advance (st, n, rng);
            lfoDisplayPhase[li] = lfos[li].getDisplayPhase (phaseOffset);
        }

        // --- Pitch -------------------------------------------------------------
        const float glideSeconds = v (vp, P::Glide) * 0.001f;
        if (glideSeconds < 0.001f || fresh)
            currentNote = targetNote;
        else
            currentNote += (targetNote - currentNote) * dsp::onePoleCoeff (glideSeconds * 0.33f, sr, static_cast<float> (n));

        sinceStart += dtSeconds;
        const float vibDelay = v (vp, P::VibDelay);
        float vibAmount = 1.0f;
        if (vibDelay > 0.001f)
            vibAmount = dsp::clamp01 ((sinceStart - 0.5f * vibDelay) / (0.5f * vibDelay));
        vibPhase = dsp::wrap01 (vibPhase + v (vp, P::VibRate) * dtSeconds);
        const float vibCents = std::sin (dsp::kTwoPi * vibPhase) * v (vp, P::VibDepth) * vibAmount;

        // Analog drift: slow wander per unison voice and on the cutoff, plus a fixed per-note offset
        const float wanderCoeff = dsp::onePoleCoeff (0.6f, sr, static_cast<float> (n));
        const int ticksPerChange = static_cast<int> (0.9f * sr / static_cast<float> (n));
        dsp::Dco::Targets t;
        for (size_t u = 0; u < pitchWander.size(); ++u)
            t.driftCents[u] = pitchWander[u].tick (rng, wanderCoeff, ticksPerChange) * in.drift * 7.0f;
        const float cutoffDriftCents = cutoffWander.tick (rng, wanderCoeff, ticksPerChange) * in.drift * 45.0f;

        const float rangeSemis = static_cast<float> ((vi (vp, P::OscRange) - 2) * 12);
        const float pitch = currentNote + rangeSemis + v (vp, P::OscTune) + v (vp, P::OscFine) * 0.01f
                            + in.bendSemitones + (vibCents + noteDrift * in.drift * 4.0f) * 0.01f;

        // --- DCO / noise ---------------------------------------------------------
        t.hz = dsp::midiToHz (pitch);
        t.shape = v (vp, P::OscShape);
        t.pw = v (vp, P::OscPw);
        t.level = v (vp, P::OscLevel);
        t.subLevel = v (vp, P::SubLevel);
        t.subShape = v (vp, P::SubShape);
        t.subDivide = vi (vp, P::SubOctave) == 0 ? 2.0f : 4.0f;
        t.unison = vi (vp, P::UniVoices);
        t.detuneCents = v (vp, P::UniDetune);
        t.spread = v (vp, P::UniSpread);
        if (fresh)
            dco.start (rng, t);
        else
            dco.setTargets (t, n);
        noise.setTargets (v (vp, P::NoiseLevel), v (vp, P::NoiseTone), n);

        // --- Filters -------------------------------------------------------------
        updateFilterMode (vi (vp, P::FilterType));
        const float keyTrack = v (vp, P::FilterKey) * (currentNote - 60.0f) / 12.0f;
        const float cutoff = v (vp, P::Cutoff) * std::exp2 (keyTrack + cutoffDriftCents / 1200.0f);
        const float reso = v (vp, P::Reso);
        const float drive = v (vp, P::Drive);
        const float driveGain = 0.4f * std::exp2 (drive * 3.5f);
        const float makeup = (1.0f + drive) / driveGain;

        const float g = dsp::prewarp (cutoff, sr);
        const float k = filterType == 0 ? dsp::ladderFeedback (reso) : dsp::svfDamping (reso);
        const float hg = dsp::prewarp (v (vp, P::HpfCutoff), sr);

        // --- Amp -----------------------------------------------------------------
        const float ampVel = v (vp, P::AmpVel);
        const float velGain = 1.0f - ampVel + ampVel * velocity;
        ampLevel = envs[0].getValue() * velGain;
        const float pan = std::clamp (v (vp, P::Pan), -1.0f, 1.0f);
        const float angle = (pan + 1.0f) * 0.25f * dsp::kPi;
        const float gain = ampLevel * makeup * kVoiceGain;
        const float targetL = gain * std::cos (angle) * 1.41421356f;
        const float targetR = gain * std::sin (angle) * 1.41421356f;

        if (fresh)
        {
            lpG.snap (g);
            lpK.snap (k);
            hpG.snap (hg);
            inGain.snap (driveGain);
            gainL.snap (0.0f);
            gainR.snap (0.0f);
            fresh = false;
        }
        lpG.set (g, n);
        lpK.set (k, n);
        hpG.set (hg, n);
        inGain.set (driveGain, n);
        gainL.set (targetL, n);
        gainR.set (targetR, n);
    }

    void Voice::render (float* outL, float* outR, int n) noexcept
    {
        float bufL[kControlInterval];
        float bufR[kControlInterval];
        std::fill (bufL, bufL + n, 0.0f);
        std::fill (bufR, bufR + n, 0.0f);

        dco.render (bufL, bufR, n);
        noise.render (bufL, bufR, n, rng);

        auto& hpL = hpf[0];
        auto& hpR = hpf[1];
        if (filterType == 0)
        {
            for (int i = 0; i < n; ++i)
            {
                const float g = lpG.next(), k = lpK.next(), hg = hpG.next(), ig = inGain.next();
                const float xl = hpL.process (bufL[i], hg, kHpfDamping).high * ig;
                const float xr = hpR.process (bufR[i], hg, kHpfDamping).high * ig;
                outL[i] += ladder[0].process (xl, g, k) * gainL.next();
                outR[i] += ladder[1].process (xr, g, k) * gainR.next();
            }
        }
        else
        {
            for (int i = 0; i < n; ++i)
            {
                const float g = lpG.next(), k = lpK.next(), hg = hpG.next(), ig = inGain.next();
                const float xl = dsp::fastTanh (hpL.process (bufL[i], hg, kHpfDamping).high * ig);
                const float xr = dsp::fastTanh (hpR.process (bufR[i], hg, kHpfDamping).high * ig);
                outL[i] += svf[0].process (xl, g, k).low * gainL.next();
                outR[i] += svf[1].process (xr, g, k).low * gainR.next();
            }
        }
    }
} // namespace gs2
