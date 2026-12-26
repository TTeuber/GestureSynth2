#include "PluginProcessor.h"
#include "ParameterLayout.h"
#include "PluginEditor.h"

namespace
{
    const juce::Identifier kStateType { "GestureSynth2" };
    const juce::Identifier kStateVersion { "stateVersion" };
    const juce::Identifier kEditorWidth { "editorWidth" };
    const juce::Identifier kEditorHeight { "editorHeight" };
    const juce::Identifier kPresetId { "presetId" };
    const juce::Identifier kPresetName { "presetName" };
    constexpr int kCurrentStateVersion = 1;
} // namespace

PluginProcessor::PluginProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undoManager, kStateType, gs2::createParameterLayout()),
      modulation (apvts, undoManager, engine)
{
    gs2::ParamSources sources {};
    for (const auto& s : gs2::paramSpecs())
    {
        const auto i = static_cast<size_t> (s.id);
        parameters[i] = apvts.getParameter (s.key);
        sources[i] = apvts.getRawParameterValue (s.key);
        jassert (parameters[i] != nullptr && sources[i] != nullptr);
    }
    engine.setParameterSources (sources);
    modulation.attach();
    startTimerHz (60);
}

void PluginProcessor::applyMidiLearn()
{
    midiLearn.drain ([this] (gs2::P p, float norm) {
        auto* param = this->param (p);
        if (std::abs (param->getValue() - norm) > 1.0e-6f)
            param->setValueNotifyingHost (norm);
    });
}

PluginProcessor::~PluginProcessor() = default;

void PluginProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
}

void PluginProcessor::releaseResources()
{
    engine.reset();
}

bool PluginProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void PluginProcessor::sendUiMidi (const juce::MidiMessage& message)
{
    if (message.getRawDataSize() > 3)
        return;
    const auto scope = uiMidiFifo.write (1);
    if (scope.blockSize1 + scope.blockSize2 == 0)
        return;
    auto& e = uiMidiEvents[static_cast<size_t> (scope.blockSize1 > 0 ? scope.startIndex1 : scope.startIndex2)];
    e.size = message.getRawDataSize();
    std::memcpy (e.bytes, message.getRawData(), static_cast<size_t> (e.size));
}

void PluginProcessor::drainUiMidi (juce::MidiBuffer& midi)
{
    const auto ready = uiMidiFifo.getNumReady();
    if (ready == 0)
        return;
    const auto scope = uiMidiFifo.read (ready);
    for (int i = 0; i < scope.blockSize1; ++i)
    {
        const auto& e = uiMidiEvents[static_cast<size_t> (scope.startIndex1 + i)];
        midi.addEvent (e.bytes, e.size, 0);
    }
    for (int i = 0; i < scope.blockSize2; ++i)
    {
        const auto& e = uiMidiEvents[static_cast<size_t> (scope.startIndex2 + i)];
        midi.addEvent (e.bytes, e.size, 0);
    }
}

void PluginProcessor::handleMidi (const juce::MidiMessage& m)
{
    const int ch = m.getChannel();
    if (m.isController())
        midiLearn.handleController (m.getControllerNumber(), m.getControllerValue());
    if (m.isNoteOn())
        engine.noteOn (ch, m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff())
        engine.noteOff (ch, m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isPitchWheel())
        engine.pitchBend (ch, juce::jlimit (-1.0f, 1.0f, static_cast<float> (m.getPitchWheelValue() - 8192) / 8191.0f));
    else if (m.isAllNotesOff())
        engine.allNotesOff();
    else if (m.isAllSoundOff())
        engine.allSoundOff();
    else if (m.isController())
        engine.controller (ch, m.getControllerNumber(), static_cast<float> (m.getControllerValue()) / 127.0f);
    else if (m.isChannelPressure())
        engine.channelPressure (ch, static_cast<float> (m.getChannelPressureValue()) / 127.0f);
    else if (m.isAftertouch())
        engine.polyPressure (ch, m.getNoteNumber(), static_cast<float> (m.getAfterTouchValue()) / 127.0f);
}

void PluginProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    buffer.clear();
    if (buffer.getNumChannels() < 2 || numSamples == 0)
        return;

    drainUiMidi (midi);

    gs2::Transport transport;
    if (auto* playHead = getPlayHead())
    {
        if (const auto position = playHead->getPosition())
        {
            if (const auto bpm = position->getBpm())
            {
                transport.bpm = *bpm;
                transport.hostHasTempo = true;
            }
            if (const auto ppq = position->getPpqPosition())
                transport.ppqAtBlockStart = *ppq;
            transport.hostPlaying = position->getIsPlaying();
        }
    }

    auto* left = buffer.getWritePointer (0);
    auto* right = buffer.getWritePointer (1);

    engine.beginBlock (transport, numSamples);
    int position = 0;
    for (const auto metadata : midi)
    {
        const int eventPos = juce::jlimit (0, numSamples, metadata.samplePosition);
        if (eventPos > position)
        {
            engine.render (left + position, right + position, eventPos - position);
            position = eventPos;
        }
        handleMidi (metadata.getMessage());
    }
    if (position < numSamples)
        engine.render (left + position, right + position, numSamples - position);
    engine.endBlock();
}

juce::AudioProcessorEditor* PluginProcessor::createEditor()
{
    return new PluginEditor (*this);
}

void PluginProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty (kStateVersion, kCurrentStateVersion, nullptr);
    state.setProperty (kEditorWidth, editorWidth, nullptr);
    state.setProperty (kEditorHeight, editorHeight, nullptr);
    state.setProperty (kPresetId, presets.getCurrentId(), nullptr);
    state.setProperty (kPresetName, presets.getCurrentName(), nullptr);
    state.removeChild (state.getChildWithName (gs2::MidiLearn::treeType), nullptr);
    state.appendChild (midiLearn.toTree(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void PluginProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    auto tree = juce::ValueTree::fromXml (*xml);
    // The controller map isn't part of the parameter tree
    const auto learnTree = tree.getChildWithName (gs2::MidiLearn::treeType);
    midiLearn.fromTree (learnTree);
    tree.removeChild (learnTree, nullptr);
    editorWidth = juce::jlimit (400, 4000, static_cast<int> (tree.getProperty (kEditorWidth, editorWidth)));
    editorHeight = juce::jlimit (250, 2500, static_cast<int> (tree.getProperty (kEditorHeight, editorHeight)));
    apvts.replaceState (tree);
    modulation.attach();
    presets.setCurrent (tree.getProperty (kPresetId, {}).toString(), tree.getProperty (kPresetName, "init").toString());
    undoManager.clearUndoHistory();
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PluginProcessor();
}
