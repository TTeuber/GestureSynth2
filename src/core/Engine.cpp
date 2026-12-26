#include "Engine.h"

namespace gs
{
namespace
{
    double beatsOf (float division) { return double (kDivisionBeats[size_t (std::clamp (int (division + 0.5f), 0, int (kDivisionBeats.size()) - 1))]); }

    constexpr float kOutputGain = 0.75f;
} // namespace

Engine::Engine()
{
    for (int i = 0; i < kNumParams; ++i)
        targets[size_t (i)] = kParams[size_t (i)].toNorm (kParams[size_t (i)].def);
    for (auto& t : mod.tables)
        t.render (LfoShape::sine());
    prepare (48000.0);
}

void Engine::prepare (double sr)
{
    sampleRate = sr;
    oversample = sr < 80000.0 ? kOversample : 1;
    tickLength = sr < 80000.0 ? 16 : (sr < 160000.0 ? 32 : (sr < 320000.0 ? 64 : kMaxTick));

    context.norm = &norm;
    context.real = &real;
    context.routes = &mod.routes;
    context.tables = &mod.tables;
    context.seconds = float (double (tickLength) / sr);
    context.sampleRate = float (sr * oversample);
    context.samples = tickLength * oversample;

    chorus.prepare (float (sr));
    delay.prepare (float (sr));
    reverb.prepare (float (sr));
    reset();
}

void Engine::reset()
{
    random.state = 0x2f6e2b1u;
    for (auto& v : voices)
        v.prepare (random.next());
    for (auto& l : sharedLfos)
        l.seed (random.next());
    for (auto& c : channels)
        c = {};
    polyPressure.fill (0.0f);
    screenBend.fill (0.0f);
    screenSlide.fill (0.0f);
    wheel = wheelNow = 0.0f;
    expression = expressionNow = 1.0f;
    arp = {};
    arpClock = 0.0;
    stackSize = 0;
    lastPitch = -1.0f;
    newest = 0;
    queued = 0;
    tickPosition = 0;
    beats = 0.0;
    snapParams = true;
    for (auto& d : decimators)
        d.reset();
    chorus.reset();
    delay.reset();
    reverb.reset();
}

void Engine::setParams (const ParamValues& normalised) { targets = normalised; }

void Engine::push (const Event& e)
{
    // Full only if a host sends over a thousand events in one block. Note-offs are
    // what must not be lost, so they may still replace the newest event.
    if (queued < int (queue.size()))
        queue[size_t (queued++)] = e;
    else if (e.type == Event::noteOff || e.type == Event::allOff)
        queue[queue.size() - 1] = e;
}

int Engine::activeVoices() const
{
    int n = 0;
    for (const auto& v : voices)
        n += v.active() ? 1 : 0;
    return n;
}

float Engine::tailSeconds() const
{
    float t = value (P::env1_r);
    if (isOn (P::dly_on))
    {
        const float time = isOn (P::dly_sync) ? float (beatsOf (value (P::dly_div)) * 60.0 / bpm) : value (P::dly_time);
        const float fbk = std::max (0.01f, value (P::dly_fbk) * 0.98f);
        t += std::min (60.0f, time * (1.0f + -6.9f / std::log (fbk)));
    }
    if (isOn (P::rev_on))
        t += value (P::rev_decay) + value (P::rev_pre);
    return t;
}

//==============================================================================

void Engine::process (float* left, float* right, int n, const Transport& transport)
{
    if (transport.bpm > 0.0)
        bpm = transport.bpm;
    else
        bpm = double (def (P::tempo).fromNorm (targets[size_t (idx (P::tempo))]));

    songPlaying = transport.playing;
    if (songPlaying)
        beats = transport.beats;
    const double beatsPerSample = bpm / 60.0 / sampleRate;

    int done = 0, next = 0;
    while (done < n)
    {
        if (tickPosition == 0)
        {
            updateParams();
            switchArp(); // before the notes, or it would silence ones played this moment
            while (next < queued && queue[size_t (next)].offset <= done)
                handle (queue[size_t (next++)]);
            startTick();
        }

        const int count = std::min (n - done, tickLength - tickPosition);
        const int osOffset = tickPosition * oversample, osCount = count * oversample;
        std::fill_n (osLeft.begin() + osOffset, osCount, 0.0f);
        std::fill_n (osRight.begin() + osOffset, osCount, 0.0f);
        for (auto& v : voices)
            v.render (context, osLeft.data(), osRight.data(), osOffset, osCount);

        float* l = left + done;
        float* r = right + done;
        for (int i = 0; i < count; ++i)
        {
            const auto o = size_t (osOffset + i * oversample);
            l[i] = (oversample == 2 ? decimators[0].decimate (osLeft[o], osLeft[o + 1]) : osLeft[o]) * kOutputGain;
            r[i] = (oversample == 2 ? decimators[1].decimate (osRight[o], osRight[o + 1]) : osRight[o]) * kOutputGain;
        }
        renderEffects (l, r, count);

        beats += beatsPerSample * count;
        done += count;
        tickPosition = (tickPosition + count) % tickLength;
    }

    // Anything after the last tick boundary waits for the next block.
    int left_ = 0;
    for (; next < queued; ++next)
    {
        auto e = queue[size_t (next)];
        e.offset = std::max (0, e.offset - n);
        queue[size_t (left_++)] = e;
    }
    queued = left_;

    float peakL = 0.0f, peakR = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        peakL = std::max (peakL, std::abs (left[i]));
        peakR = std::max (peakR, std::abs (right[i]));
    }
    const auto raise = [] (std::atomic<float>& a, float v)
    {
        if (v > a.load (std::memory_order_relaxed))
            a.store (v, std::memory_order_relaxed);
    };
    raise (meters.peaks[0], peakL);
    raise (meters.peaks[1], peakR);
    publish();
}

//==============================================================================

void Engine::updateParams()
{
    const float follow = snapParams ? 1.0f : 1.0f - std::exp (-context.seconds / 0.008f);
    for (size_t i = 0; i < size_t (kNumParams); ++i)
    {
        const float t = targets[i];
        if (norm[i] == t && ! snapParams)
            continue;
        // Only continuous destinations need smoothing; the rest act at once.
        const bool smooth = kParams[i].dest != Dest::none && std::abs (t - norm[i]) > 1.0e-5f;
        norm[i] = smooth ? norm[i] + (t - norm[i]) * follow : t;
        real[i] = kParams[i].fromNorm (norm[i]);
    }
    snapParams = false;
}

void Engine::startTick()
{
    const float glideWheel = 1.0f - std::exp (-context.seconds / 0.01f);
    wheelNow += (wheel - wheelNow) * glideWheel;
    expressionNow += (expression - expressionNow) * glideWheel;

    updateSettings();
    tickArp();

    for (auto& v : voices)
        v.tick (context, expressionFor (v));

    updateGlobals();
}

void Engine::updateSettings()
{
    for (int i = 0; i < kNumEnvs; ++i)
    {
        const auto at = [&] (P p) { return value (offset (p, i * kEnvStride)); };
        auto& e = context.envs[size_t (i)];
        e.attack = at (P::env1_a);
        e.decay = at (P::env1_d);
        e.sustain = at (P::env1_s);
        e.release = at (P::env1_r);
        e.attackCurve = at (P::env1_ac);
        e.decayCurve = at (P::env1_dc);
        e.releaseCurve = at (P::env1_rc);
    }

    for (int i = 0; i < kNumLfos; ++i)
    {
        const auto at = [&] (P p) { return value (offset (p, i * kLfoStride)); };
        auto& l = context.lfos[size_t (i)];
        l.mode = LfoMode (int (at (P::lfo1_mode) + 0.5f));
        l.trigger = LfoTrigger (int (at (P::lfo1_trig) + 0.5f));
        const bool sync = at (P::lfo1_sync) > 0.5f;
        const double division = beatsOf (at (P::lfo1_div));
        l.cyclesPerSecond = sync ? bpm / 60.0 / division : double (at (P::lfo1_rate));
        l.songCycles = sync ? beats / division : beats * 60.0 / bpm * double (at (P::lfo1_rate));
        l.phase = at (P::lfo1_phase);
        l.fade = at (P::lfo1_fade);

        auto& shared = sharedLfos[size_t (i)];
        if (l.trigger != LfoTrigger::note)
            context.sharedLfos[size_t (i)] = shared.tick (l, mod.tables[size_t (i)], context.seconds);
        context.sharedPhases[size_t (i)] = shared.currentPhase();
        context.macros[size_t (i)] = value (offset (P::macro1, i));
    }
    context.wheel = wheelNow;
    context.expression = expressionNow;
}

// Effects and the arpeggiator exist once, so their modulation is worked out once,
// taking per-voice sources from the most recently played voice.
void Engine::updateGlobals()
{
    const Voice* latest = nullptr;
    for (const auto& v : voices)
        if (v.active() && (latest == nullptr || v.startedAt > latest->startedAt))
            latest = &v;

    if (latest != nullptr)
    {
        newest = int (latest - voices.data());
        globalSources = latest->sources;
    }
    else
    {
        for (int i = 0; i < kNumEnvs; ++i)
            globalSources[size_t (Src::env1) + size_t (i)] = 0.0f;
        for (int i = 0; i < kNumLfos; ++i)
            if (context.lfos[size_t (i)].trigger != LfoTrigger::note)
                globalSources[size_t (i)] = context.sharedLfos[size_t (i)];
        globalSources[size_t (Src::wheel)] = wheelNow;
        globalSources[size_t (Src::expression)] = expressionNow;
        for (int i = 0; i < kNumMacros; ++i)
            globalSources[size_t (Src::macro1) + size_t (i)] = context.macros[size_t (i)];
    }

    globalValues = norm;
    for (const auto& r : mod.routes)
        if (r.isActive() && kParams[size_t (r.dest)].dest != Dest::none)
            globalValues[size_t (r.dest)] += routeOffset (r, globalSources[size_t (r.source)]);
    for (size_t i = 0; i < size_t (kNumParams); ++i)
        globalValues[i] = clamp01 (globalValues[i]);
}

//==============================================================================

void Engine::handle (const Event& e)
{
    auto& c = channels[std::min<size_t> (e.channel, kNumChannels - 1)];
    const auto note = size_t (e.note & 127);
    Player player { *this };

    switch (e.type)
    {
        case Event::noteOn:
            if (e.channel == kScreenChannel)
                screenBend[note] = screenSlide[note] = 0.0f;
            polyPressure[note] = 0.0f;
            if (! arp.hasKeys())
            {
                arp.restart();
                arpClock = 0.0;
            }
            arp.keyDown (e.note, e.channel, e.value, isOn (P::arp_on) && isOn (P::arp_hold));
            if (! isOn (P::arp_on))
                playNote (e.note, e.channel, e.value);
            break;

        case Event::noteOff:
            arp.keyUp (e.note, isOn (P::arp_on) && isOn (P::arp_hold));
            if (! isOn (P::arp_on))
                stopNote (e.note, e.channel);
            break;

        case Event::bend:
            if (e.channel == kScreenChannel)
                screenBend[note] = e.value;
            else
                c.bend = e.value;
            break;

        case Event::pressure: c.pressure = e.value; break;
        case Event::notePressure: polyPressure[note] = e.value; break;
        case Event::slide:
            if (e.channel == kScreenChannel)
                screenSlide[note] = e.value;
            else
                c.slide = e.value;
            break;
        case Event::wheel: wheel = e.value; break;
        case Event::expression: expression = e.value; break;
        case Event::sustain: setSustain (e.channel, e.value >= 0.5f); break;

        case Event::allOff:
            arp.silence (player);
            arp.clearKeys();
            for (auto& ch : channels)
                ch.sustain = false;
            releaseAll();
            break;
    }
}

Expression Engine::expressionFor (const Voice& v) const
{
    if (! v.active())
        return {};

    const auto note = size_t (v.note & 127);
    const auto& c = channels[size_t (v.channel)];
    const float bendRange = value (P::bend_range);
    Expression x;

    if (v.channel == kScreenChannel)
    {
        x.bendSemitones = screenBend[note] + channels[0].bend * bendRange;
        x.bend = channels[0].bend;
        x.pressure = polyPressure[note];
        x.slide = screenSlide[note];
    }
    else if (isOn (P::mpe_on))
    {
        // Lower zone: channel 1 speaks for everyone, the rest for their own note.
        const auto& master = channels[0];
        const bool member = v.channel > 0;
        x.bendSemitones = master.bend * bendRange + (member ? c.bend * value (P::mpe_range) : 0.0f);
        x.bend = std::clamp (master.bend + (member ? c.bend : 0.0f), -1.0f, 1.0f);
        x.pressure = std::max ({ master.pressure, c.pressure, polyPressure[note] });
        x.slide = member ? c.slide : master.slide;
    }
    else
    {
        x.bendSemitones = c.bend * bendRange;
        x.bend = c.bend;
        x.pressure = std::max (c.pressure, polyPressure[note]);
        x.slide = c.slide;
    }
    return x;
}

//==============================================================================

void Engine::switchArp()
{
    const bool on = isOn (P::arp_on), hold = on && isOn (P::arp_hold);
    if (on != arpWasOn)
    {
        arpWasOn = on;
        Player player { *this };
        arp.silence (player);
        releaseAll();
        arp.restart();
        arpClock = 0.0;
    }
    if (arpWasHold && ! hold)
        arp.dropReleased();
    arpWasHold = hold;
}

void Engine::tickArp()
{
    if (! arpWasOn)
        return;
    Player player { *this };

    ArpSettings s;
    s.mode = ArpMode (int (value (P::arp_mode) + 0.5f));
    s.octaves = int (value (P::arp_oct) + 0.5f);
    s.steps = std::max (1, int (value (P::arp_steps) + 0.5f));
    s.gate = globalValues[size_t (idx (P::arp_gate))];
    s.swing = globalValues[size_t (idx (P::arp_swing))];
    s.hold = arpWasHold;
    for (int i = 0; i < kNumArpSteps; ++i)
        s.levels[size_t (i)] = value (offset (P::arp_s1, i));

    double position = arpClock;
    if (isOn (P::arp_sync))
    {
        const double division = beatsOf (value (P::arp_div));
        if (songPlaying)
            position = beats / division;
        else
            arpClock += double (context.seconds) * bpm / 60.0 / division;
    }
    else
    {
        arpClock += double (context.seconds) * double (def (P::arp_rate).fromNorm (globalValues[size_t (idx (P::arp_rate))]));
    }
    arp.tick (position, s, random, player);
}

//==============================================================================

Voice& Engine::chooseVoice (int note, int channel)
{
    const int limit = std::clamp (int (value (P::voice_count) + 0.5f), 1, kMaxVoices);

    // The same key again reuses its voice.
    for (int i = 0; i < limit; ++i)
        if (voices[size_t (i)].note == note && voices[size_t (i)].channel == channel)
            return voices[size_t (i)];
    for (int i = 0; i < limit; ++i)
        if (! voices[size_t (i)].active())
            return voices[size_t (i)];

    // Steal: the quietest voice already fading, or failing that the oldest.
    Voice* best = nullptr;
    for (int i = 0; i < limit; ++i)
    {
        auto& v = voices[size_t (i)];
        if (v.releasing() && (best == nullptr || v.loudness() < best->loudness()))
            best = &v;
    }
    if (best != nullptr)
        return *best;
    for (int i = 0; i < limit; ++i)
    {
        auto& v = voices[size_t (i)];
        if (best == nullptr || v.startedAt < best->startedAt)
            best = &v;
    }
    return *best;
}

void Engine::playNote (int note, int channel, float velocity)
{
    const int mode = int (value (P::voice_mode) + 0.5f);
    if (mode != lastMode)
    {
        releaseAll();
        lastMode = mode;
    }

    const bool canGlide = value (P::glide) > 0.001f && lastPitch >= 0.0f;

    if (mode == 0)
    {
        chooseVoice (note, channel).start (note, channel, velocity, canGlide ? lastPitch : -1.0f, true, ++age);
    }
    else
    {
        // One voice, last note wins, and earlier keys are remembered.
        const bool overlapping = stackSize > 0;
        stopNote (note, channel);
        if (stackSize < int (stackNotes.size()))
            stackNotes[size_t (stackSize++)] = { note, channel, velocity };

        auto& v = voices[0];
        const bool legato = mode == 2;
        if (legato && overlapping && v.active() && v.held)
            v.start (note, channel, velocity, -1.0f, false, ++age);
        else
            v.start (note, channel, velocity, canGlide && ! legato ? (v.active() ? v.pitch : lastPitch) : -1.0f, true, ++age);
    }
    lastPitch = float (note);

    // Lowering the voice count lets the extra voices ring out.
    const int limit = mode == 0 ? std::clamp (int (value (P::voice_count) + 0.5f), 1, kMaxVoices) : 1;
    for (int i = limit; i < kMaxVoices; ++i)
        if (voices[size_t (i)].active() && ! voices[size_t (i)].releasing())
            voices[size_t (i)].release();
}

void Engine::stopNote (int note, int channel)
{
    // Take it out of the mono stack, whatever the mode.
    int kept = 0;
    for (int i = 0; i < stackSize; ++i)
        if (stackNotes[size_t (i)].note != note || stackNotes[size_t (i)].channel != channel)
            stackNotes[size_t (kept++)] = stackNotes[size_t (i)];
    const bool wasInStack = kept != stackSize;
    stackSize = kept;

    for (auto& v : voices)
    {
        if (! v.active() || ! v.held || v.note != note || v.channel != channel)
            continue;

        if (wasInStack && stackSize > 0)
        {
            const auto& previous = stackNotes[size_t (stackSize - 1)];
            v.start (previous.note, previous.channel, previous.velocity, -1.0f, false, ++age);
            lastPitch = float (previous.note);
        }
        else if (isSustained (channel))
        {
            v.held = false;
            v.sustained = true;
        }
        else
        {
            v.release();
        }
    }
}

void Engine::releaseAll()
{
    stackSize = 0;
    for (auto& v : voices)
        if (v.active())
            v.release();
}

bool Engine::isSustained (int channel) const
{
    return channels[size_t (channel)].sustain || channels[0].sustain;
}

void Engine::setSustain (int channel, bool down)
{
    channels[std::min<size_t> (size_t (channel), kNumChannels - 1)].sustain = down;
    if (down)
        return;
    for (auto& v : voices)
        if (v.active() && v.sustained && ! isSustained (v.channel))
            v.release();
}

//==============================================================================

void Engine::renderEffects (float* left, float* right, int n)
{
    const auto g = [&] (P p) { return def (p).fromNorm (globalValues[size_t (idx (p))]); };

    Chorus::Settings c;
    c.mode = int (value (P::cho_mode) + 0.5f);
    c.rate = g (P::cho_rate);
    c.depth = g (P::cho_depth);
    c.mix = g (P::cho_mix);
    chorus.process (left, right, n, c);

    Delay::Settings d;
    d.on = isOn (P::dly_on);
    d.time = g (P::dly_time);
    if (isOn (P::dly_sync)) // modulation still bends a synced time, as a ratio
        d.time *= float (beatsOf (value (P::dly_div)) * 60.0 / bpm) / value (P::dly_time);
    d.feedback = g (P::dly_fbk);
    d.mix = g (P::dly_mix);
    d.highPass = g (P::dly_hp);
    d.lowPass = g (P::dly_lp);
    d.drive = value (P::dly_drive);
    d.wow = value (P::dly_wow);
    d.smear = value (P::dly_diff);
    d.pingPong = isOn (P::dly_ping);
    delay.process (left, right, n, d);

    Reverb::Settings r;
    r.on = isOn (P::rev_on);
    r.decay = g (P::rev_decay);
    r.size = g (P::rev_size);
    r.mix = g (P::rev_mix);
    r.damp = g (P::rev_damp);
    r.bass = g (P::rev_bass);
    r.pre = value (P::rev_pre);
    r.width = value (P::rev_width);
    r.wow = value (P::rev_wow);
    reverb.process (left, right, n, r);

    for (int i = 0; i < n; ++i)
    {
        left[i] = limitSoftly (left[i]);
        right[i] = limitSoftly (right[i]);
    }
}

void Engine::publish()
{
    constexpr auto relaxed = std::memory_order_relaxed;
    const auto& v = voices[size_t (newest)];
    const bool sounding = v.active();

    for (size_t i = 0; i < size_t (kNumParams); ++i)
        if (kParams[i].dest != Dest::none)
            meters.values[i].store (sounding && kParams[i].dest == Dest::voice ? v.modulated[i] : globalValues[i], relaxed);
    for (size_t i = 0; i < size_t (kNumSources); ++i)
        meters.sources[i].store (globalSources[i], relaxed);
    for (size_t i = 0; i < kNumLfos; ++i)
        meters.lfoPhases[i].store (sounding ? v.lfoPhases[i] : context.sharedPhases[i], relaxed);
    for (size_t i = 0; i < kNumEnvs; ++i)
    {
        meters.envStages[i].store (sounding ? int (v.envs[i].currentStage()) : 0, relaxed);
        meters.envProgress[i].store (v.envs[i].stageProgress(), relaxed);
    }

    std::array<uint32_t, 4> bits {};
    for (const auto& voice : voices)
        if (voice.active() && ! voice.releasing())
            bits[size_t (voice.note >> 5) & 3] |= 1u << (voice.note & 31);
    for (size_t i = 0; i < 4; ++i)
        meters.notes[i].store (bits[i], relaxed);
    meters.arpStep.store (isOn (P::arp_on) ? arp.currentStep() : -1, relaxed);
    meters.voices.store (activeVoices(), relaxed);
}
} // namespace gs
