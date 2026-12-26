#include "UiBridge.h"

namespace
{
    // Layout of the packed telemetry frame (floats). Sent to the UI in "init".
    constexpr int kHeader = 8;
    constexpr int kVoiceStride = 5 + gs2::kNumEnvs * 3 + gs2::kNumLfos;
    constexpr int kLiveOffset = kHeader;
    constexpr int kSourceOffset = kLiveOffset + gs2::kNumParams;
    constexpr int kLfoPhaseOffset = kSourceOffset + gs2::kNumSources;
    constexpr int kVoicesOffset = kLfoPhaseOffset + gs2::kNumLfos;
    constexpr int kScopeOffset = kVoicesOffset + gs2::kMaxVoices * kVoiceStride;
    constexpr int kFrameSize = kScopeOffset + gs2::kScopeSize;

    juce::var makeFrameLayout()
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("size", kFrameSize);
        o->setProperty ("live", kLiveOffset);
        o->setProperty ("source", kSourceOffset);
        o->setProperty ("lfoPhase", kLfoPhaseOffset);
        o->setProperty ("voices", kVoicesOffset);
        o->setProperty ("voiceStride", kVoiceStride);
        o->setProperty ("numVoices", gs2::kMaxVoices);
        o->setProperty ("scope", kScopeOffset);
        o->setProperty ("scopeSize", gs2::kScopeSize);
        return o;
    }

    juce::var makeSources()
    {
        juce::Array<juce::var> list;
        for (const auto& s : gs2::kSources)
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("key", s.key);
            o->setProperty ("label", s.label);
            o->setProperty ("bipolar", s.bipolar);
            o->setProperty ("perVoice", s.perVoice);
            list.add (o);
        }
        return list;
    }
} // namespace

UiBridge::UiBridge (PluginProcessor& p) : processor (p)
{
    frameBuffer.resize (kFrameSize, 0.0f);
    for (const auto& s : gs2::paramSpecs())
        processor.apvts.addParameterListener (s.key, this);
}

UiBridge::~UiBridge()
{
    for (const auto& s : gs2::paramSpecs())
        processor.apvts.removeParameterListener (s.key, this);
}

void UiBridge::setBrowser (juce::WebBrowserComponent* b)
{
    browser = b;
}

void UiBridge::parameterChanged (const juce::String& parameterID, float)
{
    const auto p = gs2::paramFromKey (parameterID.toStdString());
    if (p == gs2::P::Count)
        return;
    dirty[static_cast<size_t> (p)].store (true, std::memory_order_relaxed);
    anyDirty.store (true, std::memory_order_release);
}

void UiBridge::emit (const juce::String& eventId, const juce::var& payload)
{
    if (browser != nullptr && uiReady)
        browser->emitEventIfBrowserIsVisible (eventId, payload);
}

void UiBridge::handleMessage (const juce::var& message)
{
    const auto type = message.getProperty ("t", {}).toString();

    // Debug aid: set GS2_UI_LOG=/some/file to record what the UI sends
    static const auto logFile = juce::SystemStats::getEnvironmentVariable ("GS2_UI_LOG", {});
    if (logFile.isNotEmpty() && type != "frame")
        juce::File (logFile).appendText (juce::JSON::toString (message, true) + "\n");

    if (type == "hello")
    {
        uiReady = true;
        sendInit();
        return;
    }
    if (! uiReady)
        return;

    if (type == "set")
        setParameter (message["key"].toString(), static_cast<float> (message["v"]));
    else if (type == "begin")
        beginGesture (message["key"].toString());
    else if (type == "end")
        endGesture (message["key"].toString());
    else if (type == "mod")
    {
        const auto op = message["op"].toString();
        const auto src = gs2::sourceFromKey (message["src"].toString().toStdString());
        const auto dst = gs2::paramFromKey (message["dst"].toString().toStdString());
        auto& mod = processor.modulation;

        if (op == "begin")
            processor.undoManager.beginNewTransaction();
        else if (op == "depth")
            mod.setDepth (src, dst, static_cast<float> (message["depth"]));
        else if (op == "remove")
        {
            processor.undoManager.beginNewTransaction();
            mod.remove (src, dst);
        }
        else if (op == "bipolar")
        {
            processor.undoManager.beginNewTransaction();
            mod.setBipolar (src, dst, static_cast<bool> (message["value"]));
        }
        else if (op == "bypass")
        {
            processor.undoManager.beginNewTransaction();
            mod.setBypassed (src, dst, static_cast<bool> (message["value"]));
        }
        else if (op == "clear")
        {
            processor.undoManager.beginNewTransaction();
            mod.clearAll();
        }
    }
    else if (type == "lfoShape")
    {
        gs2::LfoShape shape;
        if (const auto* points = message["points"].getArray())
        {
            for (const auto& pt : *points)
                if (const auto* xyc = pt.getArray(); xyc != nullptr && xyc->size() >= 3)
                    shape.push_back ({ static_cast<float> ((*xyc)[0]), static_cast<float> ((*xyc)[1]), static_cast<float> ((*xyc)[2]) });
        }
        // Validate through the same parser the state uses
        shape = gs2::shapeFromString (gs2::shapeToString (shape));
        if (! shape.empty())
        {
            if (static_cast<bool> (message.getProperty ("newTransaction", false)))
                processor.undoManager.beginNewTransaction();
            processor.modulation.setLfoShape (static_cast<int> (message["lfo"]), shape);
        }
    }
    else if (type == "midi")
    {
        if (const auto* bytes = message["bytes"].getArray(); bytes != nullptr && ! bytes->isEmpty() && bytes->size() <= 3)
        {
            uint8_t raw[3] {};
            for (int i = 0; i < bytes->size(); ++i)
                raw[i] = static_cast<uint8_t> (juce::jlimit (0, 255, static_cast<int> ((*bytes)[i])));
            processor.sendUiMidi (juce::MidiMessage (raw, bytes->size()));
        }
    }
    else if (type == "loadPreset")
        processor.presets.load (message["id"].toString());
    else if (type == "initPreset")
        processor.presets.loadInit();
    else if (type == "savePreset")
        processor.presets.saveUser (message["name"].toString());
    else if (type == "deletePreset")
        processor.presets.remove (message["id"].toString());
    else if (type == "revealPresets")
    {
        const auto folder = gs2::PresetManager::userFolder();
        folder.createDirectory();
        folder.revealToUser();
    }
    else if (type == "midiLearn")
        processor.midiLearn.learn (gs2::paramFromKey (message["key"].toString().toStdString()));
    else if (type == "midiLearnCancel")
        processor.midiLearn.cancel();
    else if (type == "midiForget")
        processor.midiLearn.forget (gs2::paramFromKey (message["key"].toString().toStdString()));
    else if (type == "undo")
        processor.undoManager.undo();
    else if (type == "redo")
        processor.undoManager.redo();
    else if (type == "resize")
    {
        if (onResizeRequest)
            onResizeRequest (static_cast<int> (message["w"]), static_cast<int> (message["h"]));
    }
    else if (type == "log")
        DBG ("[ui] " << message["msg"].toString());
    else
        DBG ("[ui] unknown message " << type);
}

void UiBridge::setParameter (const juce::String& key, float normalised)
{
    if (auto* param = processor.apvts.getParameter (key))
        param->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, normalised));
}

void UiBridge::beginGesture (const juce::String& key)
{
    if (auto* param = processor.apvts.getParameter (key))
    {
        processor.undoManager.beginNewTransaction();
        param->beginChangeGesture();
    }
}

void UiBridge::endGesture (const juce::String& key)
{
    if (auto* param = processor.apvts.getParameter (key))
        param->endChangeGesture();
}

void UiBridge::sendInit()
{
    auto* init = new juce::DynamicObject();
    init->setProperty ("product", JucePlugin_Name);
    init->setProperty ("version", JucePlugin_VersionString);
    init->setProperty ("params", juce::JSON::parse (juce::String (gs2::paramSpecsJson())));
    init->setProperty ("sources", makeSources());
    init->setProperty ("frameLayout", makeFrameLayout());

    auto* values = new juce::DynamicObject();
    for (const auto& s : gs2::paramSpecs())
        values->setProperty (s.key, processor.param (s.id)->getValue());
    init->setProperty ("values", juce::var (values));
    init->setProperty ("mods", processor.modulation.routingsAsVar());
    init->setProperty ("lfos", processor.modulation.lfoShapesAsVar());
    init->setProperty ("presets", processor.presets.asVar());
    init->setProperty ("midiMap", processor.midiLearn.asVar());

    for (auto& d : dirty)
        d.store (false, std::memory_order_relaxed);
    sentRoutingsVersion = processor.modulation.routingsVersion.load();
    sentLfoShapesVersion = processor.modulation.lfoShapesVersion.load();
    sentPresetsVersion = processor.presets.version.load();
    sentMidiMapVersion = processor.midiLearn.version.load();

    emit ("init", juce::var (init));
}

void UiBridge::sendDirtyValues()
{
    if (! anyDirty.exchange (false, std::memory_order_acq_rel))
        return;

    auto* values = new juce::DynamicObject();
    bool any = false;
    for (const auto& s : gs2::paramSpecs())
    {
        if (dirty[static_cast<size_t> (s.id)].exchange (false, std::memory_order_relaxed))
        {
            values->setProperty (s.key, processor.param (s.id)->getValue());
            any = true;
        }
    }
    if (any)
        emit ("values", juce::var (values));
}

void UiBridge::sendRoutings()
{
    const auto version = processor.modulation.routingsVersion.load();
    if (version == sentRoutingsVersion)
        return;
    sentRoutingsVersion = version;
    emit ("mods", processor.modulation.routingsAsVar());
}

void UiBridge::sendLfoShapes()
{
    const auto version = processor.modulation.lfoShapesVersion.load();
    if (version == sentLfoShapesVersion)
        return;
    sentLfoShapesVersion = version;
    emit ("lfos", processor.modulation.lfoShapesAsVar());
}

void UiBridge::sendPresets()
{
    const auto version = processor.presets.version.load();
    if (version == sentPresetsVersion)
        return;
    sentPresetsVersion = version;
    emit ("presets", processor.presets.asVar());
}

void UiBridge::sendMidiMap()
{
    const auto version = processor.midiLearn.version.load();
    if (version == sentMidiMapVersion)
        return;
    sentMidiMapVersion = version;
    emit ("midiMap", processor.midiLearn.asVar());
}

void UiBridge::sendFrame()
{
    auto& buffer = processor.engine.telemetryOutput();
    if (! buffer.fetch())
        return;
    const auto& t = buffer.readBuffer();
    if (t.counter == lastFrameCounter)
        return;
    lastFrameCounter = t.counter;

    auto* f = frameBuffer.data();
    f[0] = static_cast<float> (t.counter % 1000000u);
    f[1] = static_cast<float> (t.activeVoices);
    f[2] = static_cast<float> (t.newestVoice);
    f[3] = t.scopeHz;
    f[4] = t.peak[0];
    f[5] = t.peak[1];
    f[6] = t.bpm;
    f[7] = static_cast<float> (t.arpNote);
    std::copy (t.liveNorm.begin(), t.liveNorm.end(), f + kLiveOffset);
    std::copy (t.source.begin(), t.source.end(), f + kSourceOffset);
    std::copy (t.lfoPhase.begin(), t.lfoPhase.end(), f + kLfoPhaseOffset);
    for (int v = 0; v < gs2::kMaxVoices; ++v)
    {
        const auto& vt = t.voices[static_cast<size_t> (v)];
        auto* o = f + kVoicesOffset + v * kVoiceStride;
        o[0] = vt.note;
        o[1] = vt.active;
        o[2] = vt.held;
        o[3] = vt.level;
        o[4] = vt.pitchHz;
        for (int e = 0; e < gs2::kNumEnvs; ++e)
            for (int k = 0; k < 3; ++k)
                o[5 + e * 3 + k] = vt.env[static_cast<size_t> (e)][static_cast<size_t> (k)];
        for (int l = 0; l < gs2::kNumLfos; ++l)
            o[5 + gs2::kNumEnvs * 3 + l] = vt.lfoPhase[static_cast<size_t> (l)];
    }
    std::copy (t.scope.begin(), t.scope.end(), f + kScopeOffset);

    emit ("frame", juce::Base64::toBase64 (frameBuffer.data(), frameBuffer.size() * sizeof (float)));
}

void UiBridge::tick()
{
    if (! uiReady)
        return;
    sendDirtyValues();
    sendRoutings();
    sendLfoShapes();
    sendPresets();
    sendMidiMap();
    sendFrame();
}
