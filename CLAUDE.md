# Gesture Synth 2: notes for working on this repo

A JUCE poly synth with a web UI. It is a from-scratch rewrite of the original GestureSynth. Don't port code from the old project. The goal is a synth people want to play, and it may be sold, so keep it free of AGPL-only code.

## Layout

```
source/dsp/      Header-only DSP building blocks (oscillators, filters, envelopes…). No JUCE.
source/engine/   The synth: parameter table, modulation, voices, arp, effects. No JUCE. Built as GS2Engine.
source/plugin/   JUCE glue: AudioProcessor, APVTS, state, the WebView editor and the UI bridge.
ui/              TypeScript canvas UI (Vite). Built into one inlined index.html embedded in the binary.
tests/           Catch2 tests (engine + plugin). UI tests live next to the code as *.test.ts.
cmake/, JUCE/, modules/clap-juce-extensions/   Submodules. Don't edit them.
```

## Single source of truth

- **Parameters** are defined only in `source/engine/Params.cpp` (`paramSpecs()`). From that table come:
  - the APVTS layout (`ParameterLayout.cpp`)
  - modulation destinations (`ParamSpec::mod`)
  - the JSON the UI receives at init
- `ui/src/mock/spec.json` is a snapshot of that JSON for the browser mock. `ParamsTests` fails if it is stale. Regenerate it with `GS2_UPDATE_SPEC=1 ctest --test-dir build -R Params`.
- Parameter keys are saved in user presets. **Never rename or remove a key once released.** Add new ones and keep stateVersion migrations in `PluginProcessor::setStateInformation`.
- The value maths (`toPlain`/`toNorm`, `bendCurve`, formatting) is duplicated in `ui/src/model/params.ts` and must match the C++ exactly.

## Presets and MIDI learn

- A preset is JSON (`.gs2preset`, see `source/plugin/Presets.h`). It stores plain values by parameter key, plus routings and LFO shapes. Missing keys load as defaults, and user presets store every key.
- Factory presets are in `assets/presets/<category>/`, embedded through Pamplejuce's `Assets` target. `PresetTests` rejects unknown keys, out-of-range values and levels that are too quiet or too loud. The browser mock loads the same files.
- Every factory preset maps the macros the same way: m1 tone (cutoff), m2 motion (vibrato), m3 space (reverb and delay mix), m4 grit (drive and resonance). Keep new factory presets consistent.
- User presets live in `PresetManager::userFolder()`. `GS2_PRESET_DIR` overrides it, and the tests use that.
- MIDI learn (`MidiLearn.h`): the audio thread queues controller moves, and a 60 Hz timer on the processor applies them on the message thread. The CC map is saved in the plugin state but not in presets.

## Real-time rules (audio thread)

- No allocation, locks, logging or system calls in `Engine::render` or `processBlock`. Size every buffer in `prepare()`.
- The message thread and the audio thread talk only through:
  - `TripleBuffer` (routings, LFO tables, telemetry)
  - `std::atomic` parameter pointers
  - the UI MIDI `AbstractFifo`
- Modulation runs per 32-sample sub-block and only for destinations that actually have routings (`RoutingTable::modulatedDests`).
- To check, configure with `-DWITH_REALTIME_SANITIZER=ON` (needs Homebrew LLVM clang).

## UI architecture

- One `<canvas>` and a retained node tree (`ui/src/ui/core`). Coordinates are in a 1600×1000 reference space, scaled uniformly.
- `Store` holds parameter, modulation and LFO state, plus the latest telemetry `Frame`. Controls read from it each frame.
- `Backend` is either the JUCE bridge (`window.__JUCE__`) or `MockBackend`. The mock is used automatically in a normal browser.
- Messages: the UI sends `{t: ...}` objects on event `gs`; C++ answers with `init`/`values`/`mods`/`lfos`/`presets`/`midiMap`/`frame`. Their types are in `ui/src/model/types.ts`, and the handler is `UiBridge::handleMessage`.
- Telemetry `frame` is a base64 `Float32Array`. Its layout is sent in `init.frameLayout` (see `UiBridge.cpp`).

### Design language (easy to restyle)

- Every colour, size and typeface comes from `ui/src/theme/tokens.ts`. Change the palette there. Don't hard-code colours in controls.
- The panel is neutral ("bone" on a warm dark field). **Colour means modulation**, and each source family has one hue: env = vermilion, lfo = steel-teal, perf = moss, macro = violet.
- No boxes, borders or drop shadows. A control is a picture of its value and is filled solid. Text sitting on a fill is inverted.
- Modulation appears as rails beside each control: the range in the source's hue, plus a live notch for the current value. The patch-cord "connectors" from v1 are gone on purpose.
- Gestures are the same on every control (`controls/param-control.ts`). Add new controls by subclassing `ParamControl`.
- Dimming has one rule, `ui.dimmed()` in `ui/state.ts`. While a source is dragged, controls that can't take it dim. In the routing view, everything the source doesn't move dims.

### Where things are

- `ui/src/ui/pages/`: one function per page (voice, mod, fx, play, routes). Each places controls on the reference grid with `Page.put(node, x, y, w, h)`.
- `ui/src/ui/panels/chrome.ts`: the parts that stay on screen (top band, wheels, keyboard, macros). The source strip is built in `app.ts`.
- `ui/src/ui/controls/`: tiles, pictures (`pictures.ts`, `fx-views.ts`, `play-views.ts`), the envelope and LFO editors, switches (`basic.ts`), source chips and the context menu.
- Add `?page=mod` (or fx, play, routes) to the URL to open a page directly. Uncaught UI errors are forwarded to the plugin as `log` messages.

## Commands

```sh
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo   # configure
cmake --build build                                       # all formats (also builds ui/)
ctest --test-dir build --output-on-failure                # C++ tests
cd ui && npm run dev       # UI in the browser; open /?demo for a simulated engine (&page=mod to jump to a page)
cd ui && npm test          # UI unit tests (vitest)
cd ui && npm run typecheck
```

- **Debug the UI inside the plugin:** run a non-release build with `GS2_UI_DEV_URL=http://localhost:5173` to load the Vite dev server.
- **Log bridge traffic:** set `GS2_UI_LOG=/path/to/file` to record every message the UI sends.

## Conventions

- C++20, `gs2` namespace, Pamplejuce `.clang-format`. Engine code compiles with `-Wall -Wextra -Wshadow -Wconversion`. Keep it warning-free.
- No `My*` names. Name things for what they are.
- Work happens on branches (`v2/phase-N-*`). Don't commit to `main` without asking.

## Releasing (not done yet)

- **macOS:** Developer ID signing and notarisation.
- **Windows:** Azure Trusted Signing and an Inno Setup installer.
- **JUCE licence:** selling builds needs a commercial JUCE licence. Check the current JUCE licence tiers before release.
