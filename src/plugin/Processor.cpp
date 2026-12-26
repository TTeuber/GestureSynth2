#include "Processor.h"

#include "Editor.h"

namespace gs
{
std::function<void()> showAudioSettings;

Parameter::Parameter (const ParamDef& p)
    : AudioProcessorParameterWithID (juce::ParameterID (toJuce (p.id), 1), toJuce (p.name)),
      info (p),
      value (p.toNorm (p.def))
{
}

int Parameter::getNumSteps() const
{
    return info.isDiscrete() ? int (info.max - info.min) + 1 : AudioProcessorParameterWithID::getNumSteps();
}

juce::String Parameter::getText (float normalised, int maxLength) const
{
    const auto text = formatValue (info, info.fromNorm (normalised));
    return maxLength > 0 ? text.substring (0, maxLength) : text;
}

//==============================================================================

Processor::Processor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    for (int i = 0; i < kNumParams; ++i)
    {
        auto p = std::make_unique<Parameter> (kParams[size_t (i)]);
        parameters[size_t (i)] = p.get();
        addParameter (p.release());
    }

    if (! loadPreset ("factory/init"))
        applyPatch (Patch());
    history.clear();
    historyPosition = 0;
    commit();
    startTimerHz (10);
}

Processor::~Processor() { stopTimer(); }

juce::AudioProcessorEditor* Processor::createEditor() { return new Editor (*this); }

//==============================================================================

Patch Processor::getPatch() const
{
    const juce::ScopedLock lock (patchLock);
    auto patch = extras;
    for (size_t i = 0; i < parameters.size(); ++i)
        patch.params[i] = parameters[i]->getValue();
    return patch;
}

void Processor::applyPatch (const Patch& patch)
{
    for (size_t i = 0; i < parameters.size(); ++i)
        if (parameters[i]->getValue() != patch.params[i])
            parameters[i]->setValueNotifyingHost (patch.params[i]);
    {
        const juce::ScopedLock lock (patchLock);
        extras = patch;
        postMod();
    }
    ++revisionCount;
}

void Processor::setRoutes (const Routes& routes)
{
    const juce::ScopedLock lock (patchLock);
    if (extras.routes == routes)
        return;
    extras.routes = routes;
    postMod();
    ++revisionCount;
}

void Processor::setShape (int lfo, const LfoShape& shape)
{
    const juce::ScopedLock lock (patchLock);
    if (lfo < 0 || lfo >= kNumLfos)
        return;
    extras.shapes[size_t (lfo)] = shape;
    postMod();
    ++revisionCount;
}

void Processor::setMacroName (int macro, const juce::String& name)
{
    const juce::ScopedLock lock (patchLock);
    if (macro < 0 || macro >= kNumMacros)
        return;
    extras.macroNames[size_t (macro)] = name.trim().toLowerCase().substring (0, 12);
    ++revisionCount;
}

// Always called with patchLock held, which also keeps the mailbox to one writer.
void Processor::postMod()
{
    ModSetup setup;
    setup.routes = extras.routes;
    for (size_t i = 0; i < setup.tables.size(); ++i)
        setup.tables[i].render (extras.shapes[i]);
    modMailbox.post (setup);
}

//==============================================================================

void Processor::commit()
{
    const auto now = getPatch();
    const juce::ScopedLock lock (patchLock);
    if (! history.empty())
    {
        if (history[size_t (historyPosition)].soundsLike (now))
            return;
        history.resize (size_t (historyPosition + 1));
    }
    history.push_back (now);
    constexpr size_t limit = 200;
    if (history.size() > limit)
        history.erase (history.begin());
    historyPosition = int (history.size()) - 1;
}

bool Processor::canStep (int by) const
{
    const juce::ScopedLock lock (patchLock);
    return juce::isPositiveAndBelow (historyPosition + by, int (history.size()));
}

bool Processor::step (int by)
{
    Patch patch;
    {
        const juce::ScopedLock lock (patchLock);
        if (! canStep (by))
            return false;
        historyPosition += by;
        patch = history[size_t (historyPosition)];
    }
    applyPatch (patch);
    return true;
}

bool Processor::undo()
{
    commit(); // so an edit still in progress is not lost to redo
    return step (-1);
}

bool Processor::redo() { return step (1); }

// What the sound is compared with to say whether it has been edited.
void Processor::setOrigin (const juce::String& preset, const Patch& patch)
{
    const juce::ScopedLock lock (patchLock);
    currentPreset = preset;
    presetPatch = patch;
}

juce::String Processor::presetId() const
{
    const juce::ScopedLock lock (patchLock);
    return currentPreset;
}

bool Processor::loadPreset (const juce::String& id)
{
    Patch patch;
    if (! presets.load (id, patch))
        return false;
    applyPatch (patch);
    setOrigin (id, patch);
    commit();
    ++revisionCount;
    return true;
}

juce::String Processor::savePreset (const juce::String& name, const juce::String& category)
{
    auto patch = getPatch();
    patch.name = name.trim().toLowerCase();
    patch.category = category.trim().toLowerCase();
    const auto id = presets.save (patch);
    if (id.isNotEmpty())
    {
        {
            const juce::ScopedLock lock (patchLock);
            extras.name = patch.name;
            extras.category = patch.category;
        }
        setOrigin (id, patch);
        ++revisionCount;
    }
    return id;
}

bool Processor::isEdited() const
{
    const auto now = getPatch();
    const juce::ScopedLock lock (patchLock);
    return ! now.soundsLike (presetPatch);
}

//==============================================================================

void Processor::getStateInformation (juce::MemoryBlock& block)
{
    auto json = getPatch().toJson();
    json.getDynamicObject()->setProperty ("preset", presetId());
    const auto text = juce::JSON::toString (json, true);
    block.replaceAll (text.toRawUTF8(), text.getNumBytesAsUTF8());
}

void Processor::setStateInformation (const void* data, int size)
{
    const auto json = juce::JSON::parse (juce::String::fromUTF8 (static_cast<const char*> (data), size));
    Patch patch;
    if (! Patch::fromJson (json, patch))
        return;
    applyPatch (patch);
    const auto id = json["preset"].toString();
    Patch original;
    setOrigin (id, presets.load (id, original) ? original : patch);
    {
        const juce::ScopedLock lock (patchLock);
        history.clear();
        historyPosition = 0;
    }
    commit();
    ++revisionCount;
}

//==============================================================================

bool Processor::isBusesLayoutSupported (const BusesLayout& layout) const
{
    const auto out = layout.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void Processor::prepareToPlay (double sampleRate, int blockSize)
{
    engine.prepare (sampleRate);
    scratch.setSize (2, juce::jmax (blockSize, 32));
    eventFifo.reset();
}

void Processor::playEvent (const Event& e)
{
    const auto scope = eventFifo.write (1);
    if (scope.blockSize1 > 0)
        eventBuffer[size_t (scope.startIndex1)] = e;
}

void Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    const juce::ScopedNoDenormals noDenormals;

    if (modMailbox.collect())
        engine.setMod (modMailbox.read());

    ParamValues values;
    for (size_t i = 0; i < values.size(); ++i)
        values[i] = parameters[i]->getValue();
    engine.setParams (values);

    {
        const auto scope = eventFifo.read (eventFifo.getNumReady());
        scope.forEach ([this] (int i) { engine.push (eventBuffer[size_t (i)]); });
    }
    for (const auto metadata : midi)
        handleMidi (metadata.getMessage(), metadata.samplePosition);
    midi.clear();

    Transport transport;
    if (auto* playHead = getPlayHead())
        if (const auto position = playHead->getPosition())
        {
            transport.bpm = position->getBpm().orFallback (0.0);
            transport.beats = position->getPpqPosition().orFallback (0.0);
            transport.playing = position->getIsPlaying() && position->getPpqPosition().hasValue();
        }
    hostTempo.store (transport.bpm);

    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() >= 2)
    {
        engine.process (buffer.getWritePointer (0), buffer.getWritePointer (1), n, transport);
        for (int c = 2; c < buffer.getNumChannels(); ++c)
            buffer.clear (c, 0, n);
    }
    else if (buffer.getNumChannels() == 1)
    {
        // Hosts may send larger blocks than promised, so work through them in pieces.
        for (int done = 0; done < n;)
        {
            const int count = juce::jmin (n - done, scratch.getNumSamples());
            engine.process (scratch.getWritePointer (0), scratch.getWritePointer (1), count, transport);
            transport.beats += transport.bpm / 60.0 / getSampleRate() * count;
            for (int i = 0; i < count; ++i)
                buffer.setSample (0, done + i, 0.5f * (scratch.getSample (0, i) + scratch.getSample (1, i)));
            done += count;
        }
    }
    tail.store (engine.tailSeconds());
}

void Processor::handleMidi (const juce::MidiMessage& m, int offset)
{
    const int channel = m.getChannel() - 1;
    if (channel < 0)
        return;
    Event e;
    e.offset = offset;
    e.channel = uint8_t (channel);
    const auto send = [&] (Event::Type type, float value)
    {
        e.type = type;
        e.value = value;
        engine.push (e);
    };

    if (m.isNoteOn())
    {
        e.note = uint8_t (m.getNoteNumber());
        send (Event::noteOn, m.getFloatVelocity());
    }
    else if (m.isNoteOff())
    {
        e.note = uint8_t (m.getNoteNumber());
        send (Event::noteOff, 0.0f);
    }
    else if (m.isPitchWheel())
    {
        const int v = m.getPitchWheelValue() - 8192;
        send (Event::bend, float (v) / (v < 0 ? 8192.0f : 8191.0f));
    }
    else if (m.isChannelPressure())
    {
        send (Event::pressure, float (m.getChannelPressureValue()) / 127.0f);
    }
    else if (m.isAftertouch())
    {
        e.note = uint8_t (m.getNoteNumber());
        send (Event::notePressure, float (m.getAfterTouchValue()) / 127.0f);
    }
    else if (m.isAllNotesOff() || m.isAllSoundOff())
    {
        send (Event::allOff, 0.0f);
    }
    else if (m.isController())
    {
        const float v = float (m.getControllerValue()) / 127.0f;
        auto& r = rpn[size_t (channel)];
        switch (m.getControllerNumber())
        {
            case 1: send (Event::wheel, v); break;
            case 11: send (Event::expression, v); break;
            case 64: send (Event::sustain, v); break;
            case 74: send (Event::slide, v); break;
            case 100: r.lsb = m.getControllerValue(); break;
            case 101: r.msb = m.getControllerValue(); break;
            case 6: handleRpn (channel, m.getControllerValue()); break;
            default: break;
        }
    }
}

void Processor::handleRpn (int channel, int value)
{
    const auto& r = rpn[size_t (channel)];
    if (r.msb != 0)
        return;
    if (r.lsb == 6 && channel == 0) // MPE Configuration Message
        pendingMpe.store (value > 0 ? 1 : 0);
    else if (r.lsb == 0) // pitch bend range
        (channel == 0 ? pendingBendRange : pendingNoteRange).store (value);
}

void Processor::timerCallback()
{
    const auto take = [this] (std::atomic<int>& pending, P p)
    {
        if (const int v = pending.exchange (-1); v >= 0)
            parameter (idx (p)).setValueNotifyingHost (def (p).toNorm (float (v)));
    };
    take (pendingMpe, P::mpe_on);
    take (pendingBendRange, P::bend_range);
    take (pendingNoteRange, P::mpe_range);
}
} // namespace gs

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new gs::Processor(); }
