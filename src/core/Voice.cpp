#include "Voice.h"

namespace gs
{
namespace
{
    // Levels feel even across the control when squared.
    float taper (float x) { return x * x; }

    template <Dest D>
    constexpr int countDests()
    {
        int n = 0;
        for (const auto& p : kParams)
            n += p.dest == D ? 1 : 0;
        return n;
    }

    constexpr auto voiceDests = []
    {
        std::array<int, size_t (countDests<Dest::voice>())> a {};
        size_t n = 0;
        for (int i = 0; i < kNumParams; ++i)
            if (kParams[size_t (i)].dest == Dest::voice)
                a[n++] = i;
        return a;
    }();
} // namespace

void Voice::tick (const TickContext& c, const Expression& e)
{
    if (! active())
        return;

    //==========================================================================
    // Sources
    for (size_t i = 0; i < kNumEnvs; ++i)
        envs[i].tick (c.envs[i], c.seconds);

    // Once the envelope ends, one more tick ramps the output to zero before the
    // voice is freed, so even the shortest release never clicks.
    if (! envs[0].active() && amp.value < 1.0e-5f && ! snapRamps)
    {
        kill();
        return;
    }

    noteSeconds += c.seconds;
    const float follow = fresh ? 1.0f : 1.0f - std::exp (-c.seconds / 0.006f);
    fresh = false;
    bendSemitones += (e.bendSemitones - bendSemitones) * follow;
    bend += (e.bend - bend) * follow;
    pressure += (e.pressure - pressure) * follow;
    slide += (e.slide - slide) * follow;

    const auto& real = *c.real;
    const auto value = [&] (P p) { return real[size_t (idx (p))]; };
    const auto source = [&] (Src s) -> float& { return sources[size_t (s)]; };

    for (size_t i = 0; i < kNumLfos; ++i)
    {
        const auto& s = c.lfos[i];
        float v = c.sharedLfos[i];
        lfoPhases[i] = c.sharedPhases[i];
        if (s.trigger == LfoTrigger::note)
        {
            v = lfos[i].tick (s, (*c.tables)[i], c.seconds);
            lfoPhases[i] = lfos[i].currentPhase();
        }
        if (s.fade > 0.001f)
            v *= clamp01 (noteSeconds / s.fade);
        sources[i] = v;
        sources[size_t (Src::env1) + i] = envs[i].value();
        sources[size_t (Src::macro1) + i] = c.macros[i];
    }
    const float velocity = curve (rawVelocity, value (P::vel_curve));
    source (Src::velocity) = velocity;
    const float key = clamp01 (float (note) / 120.0f);
    source (Src::key) = curve (key, value (P::key_curve)) * 2.0f - 1.0f;
    source (Src::wheel) = c.wheel;
    source (Src::expression) = c.expression;
    source (Src::bend) = bend;
    source (Src::pressure) = curve (pressure, value (P::press_curve));
    source (Src::slide) = slide;
    source (Src::random) = randomValue;

    //==========================================================================
    // Destinations
    for (const int d : voiceDests)
        modulated[size_t (d)] = (*c.norm)[size_t (d)];
    for (const auto& r : *c.routes)
        if (r.isActive() && kParams[size_t (r.dest)].dest == Dest::voice)
            modulated[size_t (r.dest)] += routeOffset (r, sources[size_t (r.source)]);

    const auto dest = [&] (P p)
    {
        auto& n = modulated[size_t (idx (p))];
        n = clamp01 (n);
        return def (p).fromNorm (n);
    };

    //==========================================================================
    // Pitch
    const float glide = value (P::glide);
    if (glide > 0.001f)
        pitch += (target - pitch) * (1.0f - std::exp (-c.seconds / (glide * 0.22f)));
    else
        pitch = target;

    vibratoPhase += dest (P::vib_rate) * c.seconds;
    vibratoPhase -= std::floor (vibratoPhase);
    const float vib = dest (P::vib_depth);
    const float vibrato = std::sin (kTwoPi * vibratoPhase) * vib * vib * 2.0f;
    const float octave = std::round (value (P::osc_range)) - 1.0f;
    const float st = pitch + dest (P::osc_tune) + 12.0f * octave + bendSemitones + vibrato;
    const float dt = std::min (midiToHz (st) / c.sampleRate, 0.22f);

    //==========================================================================
    // Unison: pairs spread evenly in pitch, with alternate pairs swapped in the
    // stereo field so neither side ends up sharper than the other.
    stack = std::clamp (int (value (P::uni_count) + 0.5f), 1, kMaxUnison);
    const float detune = dest (P::uni_detune);
    const float spread = dest (P::uni_width);
    const float level = 1.0f / std::sqrt (float (stack));
    wide = stack > 1 && spread > 0.001f;
    for (int i = 0; i < stack; ++i)
    {
        const float u = stack == 1 ? 0.0f : 2.0f * float (i) / float (stack - 1) - 1.0f;
        const int pair = std::min (i, stack - 1 - i);
        const float side = (pair & 1) != 0 ? -u : u;
        const float angle = (side * spread + 1.0f) * kPi * 0.25f;
        ratio[size_t (i)] = semitones (u * detune * detune * 0.5f);
        gainL[size_t (i)] = level * std::cos (angle) * 1.41421356f;
        gainR[size_t (i)] = level * std::sin (angle) * 1.41421356f;
    }

    //==========================================================================
    // Filter, noise colour and level
    const float osRate = c.sampleRate;
    twoPole = value (P::lp_slope) < 0.5f;
    const auto lc = LadderCoeffs::make (dest (P::lp_cut), dest (P::lp_res), dest (P::lp_drive), osRate);
    const float highTarget = std::tan (kPi * std::min (dest (P::hp_cut), osRate * 0.4f) / osRate);

    const float tone = dest (P::osc_tone);
    const float toneHz = 150.0f * std::pow (130.0f, tone);
    toneCoeff = 1.0f - std::exp (-kTwoPi * std::min (toneHz, osRate * 0.4f) / osRate);
    toneGain = 1.0f + 5.0f * (1.0f - tone) * (1.0f - tone);

    const float touch = value (P::amp_vel);
    const float pan = (dest (P::amp_pan) + 1.0f) * kPi * 0.25f;
    const float loud = envs[0].value() * taper (dest (P::amp_level)) * lerp (1.0f, velocity, touch);

    const float inv = 1.0f / float (c.samples);
    const auto to = [&] (Ramp& r, float v)
    {
        if (snapRamps)
            r.snap (v);
        else
            r.to (v, inv);
    };
    to (inc, dt);
    to (saw, taper (dest (P::osc_saw)));
    to (pulse, taper (dest (P::osc_pulse)));
    to (width, dest (P::osc_pw));
    to (sub, taper (dest (P::osc_sub)));
    to (shape, dest (P::osc_shape));
    to (noise, taper (dest (P::osc_noise)) * 1.2f);
    to (highG, highTarget);
    to (ladderG, lc.g);
    to (ladderK, lc.k);
    to (ladderIn, lc.in);
    to (ladderOut, lc.out);
    to (panL, std::cos (pan) * 1.41421356f);
    to (panR, std::sin (pan) * 1.41421356f);
    amp.to (loud, inv); // never snapped, so notes always start from silence
    snapRamps = false;
}

void Voice::render (const TickContext&, float* left, float* right, int offset, int count)
{
    if (! active())
        return;

    const auto n = size_t (stack);
    const bool sawOn = saw.value + saw.step > 1.0e-5f || saw.value > 1.0e-5f;
    const bool pulseOn = pulse.value + pulse.step > 1.0e-5f || pulse.value > 1.0e-5f;
    const bool subOn = sub.value + sub.step > 1.0e-5f || sub.value > 1.0e-5f;

    for (int i = offset; i < offset + count; ++i)
    {
        const float dt = inc.next();
        const float sawLevel = saw.next(), pulseLevel = pulse.next(), pw = width.next();
        const float subLevel = sub.next(), subShape = shape.next(), noiseLevel = noise.next();

        float l = 0.0f, r = 0.0f;
        for (size_t u = 0; u < n; ++u)
        {
            const float d = dt * ratio[u];
            float p = phases[u] + d;
            p -= p >= 1.0f ? 1.0f : 0.0f;
            phases[u] = p;
            float v = 0.0f;
            if (sawOn)
                v += sawWave (p, d) * sawLevel;
            if (pulseOn)
                v += pulseWave (p, d, pw) * pulseLevel;
            l += v * gainL[u];
            r += v * gainR[u];
        }

        subPhase += dt * 0.5f;
        subPhase -= subPhase >= 1.0f ? 1.0f : 0.0f;
        float centre = 0.0f;
        if (subOn)
            centre += subWave (subPhase, dt * 0.5f, subShape) * subLevel;
        toneState += (random.bi() - toneState) * toneCoeff;
        centre += toneState * toneGain * noiseLevel;
        l += centre;
        r += centre;

        const float hg = highG.next(), g = ladderG.next(), k = ladderK.next();
        const float in = ladderIn.next(), out = ladderOut.next();
        const float a = amp.next();
        const float gl = panL.next() * a, gr = panR.next() * a;

        l = ladders[0].process (highs[0].process (l, hg), g, k, in, out, twoPole);
        if (wide)
        {
            r = ladders[1].process (highs[1].process (r, hg), g, k, in, out, twoPole);
        }
        else
        {
            r = l;
        }
        left[i] += l * gl;
        right[i] += r * gr;
    }

    if (! wide) // keep the idle side ready, so widening later does not click
    {
        ladders[1] = ladders[0];
        highs[1] = highs[0];
    }
}
} // namespace gs
