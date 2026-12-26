// Opens the real window with the real page in the system's web view.
#include "Pump.h"

#include "plugin/Editor.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#import <WebKit/WebKit.h>

namespace
{
using gs::idx;
using gs::P;

WKWebView* findWebView (NSView* view)
{
    if ([view isKindOfClass:[WKWebView class]])
        return (WKWebView*) view;
    for (NSView* child in view.subviews)
        if (auto* found = findWebView (child))
            return found;
    return nil;
}

struct Window
{
    explicit Window (gs::Processor& p) : editor (static_cast<gs::Editor*> (p.createEditorAndMakeActive()))
    {
        editor->addToDesktop (0);
        editor->setVisible (true);
        if (! pumpUntil (15000, [&] { return editor->isPageReady(); }))
            FAIL ("the page did not start: " << run ("document.readyState + ' ' + document.visibilityState + ' ' + location + ' ' + document.documentElement.outerHTML.slice(0, 600)").toString());
        pump (300);
    }
    ~Window()
    {
        editor->getAudioProcessor()->editorBeingDeleted (editor.get());
        editor = nullptr;
        pump (50);
    }

    juce::var run (const juce::String& script)
    {
        juce::var result;
        bool done = false;
        editor->getBrowser().evaluateJavascript (script, [&] (const juce::WebBrowserComponent::EvaluationResult& r)
        {
            if (const auto* error = r.getError())
                UNSCOPED_INFO (error->message);
            if (const auto* value = r.getResult())
                result = *value;
            done = true;
        });
        REQUIRE (pumpUntil (5000, [&] { return done; }));
        return result;
    }

    void picture (const juce::File& file)
    {
        auto* web = findWebView ((NSView*) editor->getWindowHandle());
        REQUIRE (web != nil);
        struct { bool done = false; juce::MemoryBlock png; } result;
        auto* r = &result;
        [web takeSnapshotWithConfiguration:nil completionHandler:^(NSImage* image, NSError*) {
            if (image != nil)
            {
                auto* bitmap = [NSBitmapImageRep imageRepWithData:[image TIFFRepresentation]];
                auto* png = [bitmap representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
                r->png.replaceAll ([png bytes], size_t ([png length]));
            }
            r->done = true;
        }];
        REQUIRE (pumpUntil (5000, [&] { return result.done; }));
        REQUIRE (result.png.getSize() > 0);
        REQUIRE (file.replaceWithData (result.png.getData(), result.png.getSize()));
    }

    std::unique_ptr<gs::Editor> editor;
};

juce::String control (P p) { return "document.querySelector('.ctl[aria-label=\"" + gs::toJuce (gs::def (p).name) + "\"]')"; }
} // namespace

TEST_CASE ("The page and the synth keep each other up to date", "[editor]")
{
    gs::Processor synth;
    synth.setRateAndBufferSizeDetails (48000.0, 512);
    synth.prepareToPlay (48000.0, 512);
    Window window (synth);
    CHECK (window.run ("document.querySelectorAll('.ctl').length").toString().getIntValue() > 60);
    CHECK (window.run ("document.fonts.check('500 40px Geist')"));

    SECTION ("a change on the page reaches the synth as one undoable edit")
    {
        const float before = synth.parameter (idx (P::osc_noise)).getValue();
        window.run (control (P::osc_noise) + ".dispatchEvent(new KeyboardEvent('keydown', { key: 'End' }))");
        CHECK (pumpUntil (2000, [&] { return synth.parameter (idx (P::osc_noise)).getValue() == 1.0f; }));
        CHECK (synth.canUndo());
        CHECK (synth.undo());
        CHECK (synth.parameter (idx (P::osc_noise)).getValue() == before);
    }
    SECTION ("a change in the synth reaches the page")
    {
        synth.parameter (idx (P::lp_res)).setValueNotifyingHost (0.42f);
        CHECK (pumpUntil (2000, [&] { return window.run (control (P::lp_res) + ".getAttribute('aria-valuetext')").toString() == "42"; }));
        synth.parameter (idx (P::lp_cut)).setValueNotifyingHost (gs::def (P::lp_cut).toNorm (440.0f));
        CHECK (pumpUntil (2000, [&] { return window.run (control (P::lp_cut) + ".getAttribute('aria-valuetext')").toString() == "440"; }));
    }
    SECTION ("routes made on the page reach the synth")
    {
        window.run ("window.__JUCE__.backend.emitEvent('gs', { t: 'routes', list: [{ from: 'lfo1', to: 'lp_cut', depth: 0.5, bipolar: true }] })");
        CHECK (pumpUntil (2000, [&] { return synth.getPatch().routes[0].source == int (gs::Src::lfo1); }));
        CHECK (synth.getPatch().routes[0].dest == idx (P::lp_cut));
    }
    SECTION ("the on-screen keys make a sound, and the page sees it")
    {
        window.run ("window.__JUCE__.backend.emitEvent('gs', { t: 'note', n: 60, v: 0.9, on: true })");
        pump (50);
        juce::AudioBuffer<float> buffer (2, 512);
        juce::MidiBuffer midi;
        float peak = 0.0f;
        for (int i = 0; i < 30; ++i)
        {
            synth.processBlock (buffer, midi);
            peak = std::max (peak, buffer.getMagnitude (0, 512));
            pump (10);
        }
        CHECK (peak > 0.05f);
        CHECK (window.run ("document.querySelectorAll('.hue-you rect.fill[y=\"1190\"][height=\"110\"]').length").toString().getIntValue() == 1);
    }
    SECTION ("nonsense from the page is ignored")
    {
        const auto before = synth.getPatch();
        for (const auto* message : { "null", "'hello'", "{ t: 'set', i: 9999, v: 1 }", "{ t: 'set', i: -1, v: 1 }", "{ t: 'shape', i: 12, points: 3 }", "{ t: 'macro', i: 77, name: 'x' }",
                                     "{ t: 'load', id: 'user/../x' }", "{ t: 'call', id: 1, name: 'nothing' }", "{ t: 'note', n: 5000, v: 9, on: false }" })
            window.run ("window.__JUCE__.backend.emitEvent('gs', " + juce::String (message) + ")");
        pump (100);
        CHECK (synth.getPatch().soundsLike (before));
    }
    SECTION ("the window follows the page's size, keeping its shape")
    {
        window.run ("window.__JUCE__.backend.emitEvent('gs', { t: 'size', units: 1200, width: 800 })");
        CHECK (pumpUntil (2000, [&] { return window.editor->getWidth() == 800; }));
        CHECK (window.editor->getHeight() == 600);
    }
}

TEST_CASE ("The window can be opened and closed again and again", "[editor]")
{
    gs::Processor synth;
    for (int i = 0; i < 4; ++i)
    {
        Window window (synth);
        window.run ("window.__JUCE__.backend.emitEvent('gs', { t: 'begin', i: 3 })"); // closed mid-drag
        pump (30);
    }
}

// Takes pictures of the real window:  GS2_PICTURES=<folder> gs_plugin_tests "[.pictures]"
TEST_CASE ("Pictures", "[.pictures]")
{
    const juce::File folder (juce::SystemStats::getEnvironmentVariable ("GS2_PICTURES", {}));
    REQUIRE (folder.createDirectory());
    gs::Processor synth;
    synth.loadPreset (juce::SystemStats::getEnvironmentVariable ("GS2_PRESET", "factory/init"));
    synth.setRateAndBufferSizeDetails (48000.0, 512);
    synth.prepareToPlay (48000.0, 512);
    Window window (synth);
    juce::AudioBuffer<float> buffer (2, 512);
    juce::MidiBuffer midi;
    for (const int note : { 48, 60, 64, 67 })
        midi.addEvent (juce::MidiMessage::noteOn (1, note, 0.8f), 0);
    for (const auto* page : { "synth", "mod", "fx", "play" })
    {
        window.run ("document.querySelector('.tab[aria-label=" + juce::String (page) + "] .hit').dispatchEvent(new PointerEvent('pointerdown', { button: 0 }))");
        for (int i = 0; i < 40; ++i)
        {
            synth.processBlock (buffer, midi);
            midi.clear();
            pump (10);
        }
        window.picture (folder.getChildFile (juce::String (page) + ".png"));
    }
}
