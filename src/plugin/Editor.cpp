#include "Editor.h"

#include "Settings.h"
#include "core/Describe.h"

#include <GsUi.h>

namespace gs
{
namespace
{
    constexpr double kUnitsWide = 1600.0; // the page's own coordinate system
    constexpr int kMinWidth = 640, kDefaultWidth = 1100, kMaxWidth = 2600;
    const juce::Colour kBackground { 0xff080c0b };

    using Object = juce::DynamicObject::Ptr;
    Object object() { return new juce::DynamicObject(); }

    double rounded (float v) { return std::round (double (v) * 10000.0) / 10000.0; }

    std::optional<juce::WebBrowserComponent::Resource> findResource (const juce::String& url)
    {
        const auto name = url == "/" || url.isEmpty() ? juce::String ("index.html") : url.fromLastOccurrenceOf ("/", false, false);
        for (int i = 0; i < GsUi::namedResourceListSize; ++i)
        {
            if (name != GsUi::originalFilenames[i])
                continue;
            int size = 0;
            const auto* data = reinterpret_cast<const std::byte*> (GsUi::getNamedResource (GsUi::namedResourceList[i], size));
            const char* type = name.endsWith (".html") ? "text/html"
                             : name.endsWith (".js")   ? "text/javascript"
                             : name.endsWith (".css")  ? "text/css"
                                                       : "font/woff2";
            return juce::WebBrowserComponent::Resource { { data, data + size }, type };
        }
        return std::nullopt;
    }

    /** The width it was last left at, or less if the whole page would not fit on this screen. */
    int openingWidth (double units)
    {
        double width = double (Settings::get ("width", kDefaultWidth));
        if (const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        {
            constexpr double kTitleBars = 90.0; // the host's own
            const auto area = display->userBounds;
            width = juce::jmin (width, double (area.getWidth()), (double (area.getHeight()) - kTitleBars) * kUnitsWide / units);
        }
        return juce::jlimit (kMinWidth, kMaxWidth, int (width));
    }
} // namespace

//==============================================================================

Editor::Editor (Processor& p) : AudioProcessorEditor (p), processor (p), browser (makeOptions())
{
    setOpaque (true);
    addAndMakeVisible (browser);

    setResizable (true, false); // the page draws its own corner handle
    const double units = Settings::get ("keys", true) ? 1340.0 : 1200.0;
    setShape (kUnitsWide / units);
    const int width = openingWidth (units);
    setSize (width, juce::roundToInt (width * units / kUnitsWide));

    auto url = juce::WebBrowserComponent::getResourceProviderRoot();
   #if GS_UI_DEV
    url = juce::SystemStats::getEnvironmentVariable ("GS2_UI_URL", url);
   #endif
    browser.goToURL (url);
    startTimerHz (60);
}

Editor::~Editor()
{
    stopTimer();
    // A window closed mid-drag must not leave the host thinking a knob is held.
    for (size_t i = 0; i < gestures.size(); ++i)
        if (gestures[i])
            processor.parameter (int (i)).endChangeGesture();
}

juce::WebBrowserComponent::Options Editor::makeOptions()
{
    using Options = juce::WebBrowserComponent::Options;
    auto options = Options()
                       .withKeepPageLoadedWhenBrowserIsHidden()
                       .withNativeIntegrationEnabled()
                       .withEventListener ("gs", [this] (const juce::var& m) { receive (m); })
                       .withResourceProvider ([] (const juce::String& url) { return findResource (url); });
   #if JUCE_WINDOWS
    options = options.withBackend (Options::Backend::webview2)
                     .withWinWebView2Options (Options::WinWebView2()
                                                  .withUserDataFolder (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("GestureSynth2"))
                                                  .withStatusBarDisabled()
                                                  .withBuiltInErrorPageDisabled()
                                                  .withBackgroundColour (kBackground));
   #endif
    return options;
}

void Editor::paint (juce::Graphics& g) { g.fillAll (kBackground); }

void Editor::resized()
{
    // Until the page has painted itself the browser is blank white, so keep it out of sight.
    browser.setBounds (pageReady ? getLocalBounds() : getLocalBounds().withSize (1, 1));
}

void Editor::setShape (double aspect)
{
    if (auto* c = getConstrainer())
    {
        c->setFixedAspectRatio (aspect);
        c->setSizeLimits (kMinWidth, juce::roundToInt (kMinWidth / aspect), kMaxWidth, juce::roundToInt (kMaxWidth / aspect));
    }
}

//==============================================================================
// Messages from the page

void Editor::receive (const juce::var& m)
{
    const auto type = m["t"].toString();
    const int i = int (m["i"]);
    const bool isParam = i >= 0 && i < kNumParams;

    if (type == "set" && isParam)
    {
        const float v = clamp01 (float (double (m["v"])));
        sent[size_t (i)] = v; // the page already shows it
        processor.parameter (i).setValueNotifyingHost (v);
    }
    else if (type == "begin" && isParam)
    {
        if (! std::exchange (gestures[size_t (i)], true))
            processor.parameter (i).beginChangeGesture();
    }
    else if (type == "end" && isParam)
    {
        if (std::exchange (gestures[size_t (i)], false))
            processor.parameter (i).endChangeGesture();
        processor.commit();
    }
    else if (type == "commit")
    {
        processor.commit();
    }
    else if (type == "routes")
    {
        processor.setRoutes (Patch::routesFromJson (m["list"]));
        sentRevision = processor.revision(); // the page made this change itself
    }
    else if (type == "shape")
    {
        processor.setShape (i, Patch::shapeFromJson (m["points"]));
        sentRevision = processor.revision();
    }
    else if (type == "macro")
    {
        processor.setMacroName (i, m["name"].toString());
        processor.commit();
    }
    else if (type == "note")
    {
        Event e;
        e.type = bool (m["on"]) ? Event::noteOn : Event::noteOff;
        e.channel = kScreenChannel;
        e.note = uint8_t (juce::jlimit (0, 127, int (m["n"])));
        e.value = clamp01 (float (double (m["v"])));
        processor.playEvent (e);
    }
    else if (type == "expr")
    {
        Event e;
        e.channel = kScreenChannel;
        e.note = uint8_t (juce::jlimit (0, 127, int (m["n"])));
        const auto play = [&] (Event::Type t, const char* key, float lo, float hi)
        {
            if (! m.hasProperty (key))
                return;
            e.type = t;
            e.value = juce::jlimit (lo, hi, float (double (m[key])));
            processor.playEvent (e);
        };
        play (Event::bend, "bend", -48.0f, 48.0f);
        play (Event::notePressure, "press", 0.0f, 1.0f);
        play (Event::slide, "slide", 0.0f, 1.0f);
    }
    else if (type == "wheel")
    {
        Event e;
        e.type = Event::wheel;
        e.value = clamp01 (float (double (m["v"])));
        processor.playEvent (e);
    }
    else if (type == "panic")
    {
        Event e;
        e.type = Event::allOff;
        processor.playEvent (e);
    }
    else if (type == "undo") processor.undo();
    else if (type == "redo") processor.redo();
    else if (type == "load") processor.loadPreset (m["id"].toString());
    else if (type == "step") processor.loadPreset (processor.presets.neighbour (processor.presetId(), int (m["by"])));
    else if (type == "setting") Settings::set (m["key"].toString(), m["value"]);
    else if (type == "size")
    {
        // units: how tall the page is, in its own 1600-wide coordinates.
        const double units = juce::jlimit (600.0, 2400.0, double (m["units"]));
        const int width = juce::jlimit (kMinWidth, kMaxWidth, m.hasProperty ("width") ? int (m["width"]) : getWidth());
        setShape (kUnitsWide / units);
        setSize (width, juce::roundToInt (width * units / kUnitsWide));
        Settings::set ("width", width);
    }
    else if (type == "audio")
    {
        if (showAudioSettings)
            showAudioSettings();
    }
    else if (type == "call")
    {
        auto reply = object();
        reply->setProperty ("id", m["id"]);
        reply->setProperty ("result", call (m["name"].toString(), m["arg"]));
        send ("reply", reply);
    }
    else if (type == "ready")
    {
        auto boot = object();
        boot->setProperty ("version", JucePlugin_VersionString);
        boot->setProperty ("standalone", juce::PluginHostType::getPluginLoadedAs() == juce::AudioProcessor::wrapperType_Standalone);
        boot->setProperty ("params", juce::JSON::parse (juce::String (describeParams())));
        boot->setProperty ("presets", describePresets());
        boot->setProperty ("patch", juce::var (describePatch().get()));
        auto settings = object();
        settings->setProperty ("theme", Settings::get ("theme", ""));
        settings->setProperty ("keys", Settings::get ("keys", true));
        boot->setProperty ("settings", juce::var (settings.get()));
        send ("boot", boot);

        sentRevision = processor.revision();
        sentPreset = processor.presetId();
        sentEdited = processor.isEdited();
        for (size_t n = 0; n < sent.size(); ++n)
            sent[n] = processor.parameter (int (n)).getValue();
    }
    else if (type == "painted")
    {
        pageReady = true;
        resized();
    }
}

juce::var Editor::call (const juce::String& name, const juce::var& argument)
{
    if (name == "savePreset")
    {
        const auto id = processor.savePreset (argument["name"].toString(), argument["category"].toString());
        auto body = object();
        body->setProperty ("list", describePresets());
        send ("presets", body);
        return id;
    }
    if (name == "deletePreset")
    {
        const bool done = processor.presets.remove (argument.toString());
        auto body = object();
        body->setProperty ("list", describePresets());
        send ("presets", body);
        return done;
    }
    if (name == "openPresetFolder")
    {
        const auto folder = PresetLibrary::userFolder();
        folder.createDirectory();
        folder.revealToUser();
        return true;
    }
    if (name == "refreshPresets")
    {
        processor.presets.refresh();
        return describePresets();
    }
    return {};
}

//==============================================================================
// Messages to the page

void Editor::send (const char* type, juce::DynamicObject::Ptr body)
{
    body->setProperty ("t", type);
    browser.emitEventIfBrowserIsVisible ("gs", juce::var (body.get()));
}

juce::var Editor::describePresets() const
{
    juce::Array<juce::var> list;
    for (const auto& e : processor.presets.list())
    {
        auto o = object();
        o->setProperty ("id", e.id);
        o->setProperty ("name", e.name);
        o->setProperty ("category", e.category);
        o->setProperty ("factory", e.factory);
        list.add (juce::var (o.get()));
    }
    return list;
}

juce::DynamicObject::Ptr Editor::describePatch() const
{
    const auto patch = processor.getPatch();
    auto o = object();
    juce::Array<juce::var> values, shapes, macros;
    for (const auto v : patch.params)
        values.add (double (v));
    for (const auto& s : patch.shapes)
        shapes.add (Patch::shapeToJson (s));
    for (const auto& n : patch.macroNames)
        macros.add (n);
    o->setProperty ("name", patch.name);
    o->setProperty ("category", patch.category);
    o->setProperty ("id", processor.presetId());
    o->setProperty ("edited", processor.isEdited());
    o->setProperty ("undo", processor.canUndo());
    o->setProperty ("redo", processor.canRedo());
    o->setProperty ("values", values);
    o->setProperty ("routes", Patch::routesToJson (patch.routes));
    o->setProperty ("shapes", shapes);
    o->setProperty ("macros", macros);
    return o;
}

void Editor::timerCallback()
{
    if (! pageReady)
        return;
    ++frame;
    sendPatchIfChanged();
    sendParameterChanges();
    if (processor.meters().voices.load() > 0 || frame % 2 == 0)
        sendMeters();
}

void Editor::sendPatchIfChanged()
{
    if (const int revision = processor.revision(); revision != sentRevision)
    {
        sentRevision = revision;
        sentEdited = processor.isEdited();
        sentPreset = processor.presetId();
        for (size_t i = 0; i < sent.size(); ++i)
            sent[i] = processor.parameter (int (i)).getValue();
        send ("patch", describePatch());
    }
    else if (frame % 10 == 0)
    {
        if (const bool edited = processor.isEdited(); edited != sentEdited)
        {
            sentEdited = edited;
            auto o = object();
            o->setProperty ("edited", edited);
            send ("edited", o);
        }
    }
}

void Editor::sendParameterChanges()
{
    juce::Array<juce::var> changes;
    for (int i = 0; i < kNumParams; ++i)
        if (const float v = processor.parameter (i).getValue(); v != sent[size_t (i)])
        {
            sent[size_t (i)] = v;
            changes.add (i);
            changes.add (double (v));
        }
    if (changes.isEmpty())
        return;
    auto o = object();
    o->setProperty ("c", changes);
    send ("params", o);
}

void Editor::sendMeters()
{
    const auto& m = processor.meters();
    juce::Array<juce::var> mod, sources, phases, stages, progress, notes, peaks;
    for (int i = 0; i < kNumParams; ++i)
        if (kParams[size_t (i)].dest != Dest::none)
            mod.add (rounded (m.values[size_t (i)].load (std::memory_order_relaxed)));
    for (const auto& s : m.sources)
        sources.add (rounded (s.load (std::memory_order_relaxed)));
    for (const auto& p : m.lfoPhases)
        phases.add (rounded (p.load (std::memory_order_relaxed)));
    for (size_t i = 0; i < kNumEnvs; ++i)
    {
        stages.add (m.envStages[i].load (std::memory_order_relaxed));
        progress.add (rounded (m.envProgress[i].load (std::memory_order_relaxed)));
    }
    for (const auto& n : m.notes)
        notes.add (juce::int64 (n.load (std::memory_order_relaxed)));
    peaks.add (rounded (processor.takePeak (0)));
    peaks.add (rounded (processor.takePeak (1)));

    auto o = object();
    o->setProperty ("m", mod);
    o->setProperty ("s", sources);
    o->setProperty ("lfo", phases);
    o->setProperty ("stage", stages);
    o->setProperty ("prog", progress);
    o->setProperty ("notes", notes);
    o->setProperty ("peak", peaks);
    o->setProperty ("arp", m.arpStep.load (std::memory_order_relaxed));
    o->setProperty ("voices", m.voices.load (std::memory_order_relaxed));
    o->setProperty ("host", processor.hostHasTempo());
    send ("meters", o);
}
} // namespace gs
