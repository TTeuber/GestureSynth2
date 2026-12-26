# Gesture Synth 2

A polyphonic synth that you play with gestures. It is built on a warm, Juno-style voice: one DCO with saw, pulse and sub, a high-pass filter, a resonant ladder filter, and chorus. Each control is a small picture of its sound, and you drag on that picture to change it. To modulate something, drag a source such as an envelope, LFO, macro or your MPE pressure onto it. You can see what is moving the sound while it plays.

![Gesture Synth 2](docs/screenshot.png)

> **Status: in development.** The synth is playable: the engine, effects, arpeggiator, interface, presets and MIDI learn are all in place. There are no signed releases yet. To try it, build it from source (see below).

## What it does

- **Voice**: one DCO per voice with up to 8 unison voices (detune and stereo spread), a blendable saw/pulse, PWM, a sub oscillator, noise, and analog-style drift.
- **Filters**: a 24 dB/12 dB resonant low-pass with drive and key tracking, plus a gentle high-pass.
- **Modulation**: 4 envelopes and 4 LFOs. LFOs can use a drawn shape, sample & hold, or smooth random drift. There are also velocity, key, random, mod wheel, pitch bend, aftertouch, MPE slide and pressure, and 4 macros. Any source can modulate any knob, with up to 64 routings.
- **Play**: poly / mono / legato modes, glide, an arpeggiator that syncs to the host, and full MPE.
- **Effects**: Juno-style chorus, a tape/BBD-style delay with wow and ping-pong, and a lush reverb.
- **Presets**: 24 factory sounds (pads, keys, bass, leads, plucks, arps, fx). Every factory sound uses the same four macros: **m1** tone, **m2** motion, **m3** space and **m4** grit.
- **MIDI learn**: right-click any control and choose *midi learn*, then move a knob on your controller.
- **Formats**: AU, VST3, CLAP and Standalone on macOS, Windows and Linux.

## Playing it

| Gesture | Does |
| --- | --- |
| Drag a control | Changes it. Pictures with two axes change two things at once. Hold <kbd>Shift</kbd> for fine control. |
| Double-click | Type a value |
| <kbd>Alt</kbd>/<kbd>Cmd</kbd>-click | Reset to default |
| Drag a source onto a control | Adds modulation |
| Click a source | Shows what it modulates. While a source is selected, dragging a control sets how much that source moves it. |
| Drag the coloured rail beside a control | Changes modulation depth |
| Right-click a control | Type a value, reset it, MIDI learn, or change, bypass or remove its modulation |
| Double-click an envelope or LFO source | Opens it in the editor on the **mod** page |

- The **routes** page lists every modulation routing in one place.
- Click the preset name to browse presets. The arrows beside it step through them. A dot after the name means you've changed the sound since loading it.
- Play from your computer keyboard: <kbd>A</kbd> is C, and the row continues up to <kbd>'</kbd>. <kbd>Z</kbd> and <kbd>X</kbd> change octave.
- The three squares at the top right switch the colour palette.

### Your presets

Saved presets are plain JSON files (`.gs2preset`) in `~/Music/Gesture Synth 2/Presets` on macOS, or `Documents/Gesture Synth 2/Presets` on Windows and Linux. To share a preset, copy its file.

## Building

Requirements: CMake 3.25+, Ninja, a C++20 compiler (Xcode 15+ / Visual Studio 2022 / clang 15+), and Node.js 20+. The web UI is built during the C++ build.

```sh
git clone --recurse-submodules <repo-url>
cd gesturesynth2
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build
ctest --test-dir build --output-on-failure
```

Built plugins are in `build/GestureSynth2_artefacts/<config>/` and are copied to your system plugin folders.

- **Linux** needs JUCE's usual packages plus `libwebkit2gtk-4.1-dev`.
- **Windows** needs the `Microsoft.Web.WebView2` NuGet package. See the CI workflow for the exact commands.

### Working on the interface

The UI is TypeScript drawn on a single canvas, in `ui/`. You don't need to rebuild the plugin to change it:

```sh
cd ui && npm install && npm run dev
```

- `http://localhost:5173/?demo` runs the UI against a simulated engine in any browser. Add `&page=mod` (or `fx`, `play`, `routes`) to open a page directly.
- To drive a real plugin from the dev server, launch a non-release build with `GS2_UI_DEV_URL=http://localhost:5173`. The plugin then loads the live UI with hot reload.

### Factory presets

Factory presets are the JSON files in `assets/presets/<category>/`. They are embedded in the plugin at build time. Any parameter a preset leaves out takes its default value. `ctest` checks that every factory preset uses real parameter names and in-range values, and that each one plays at a sensible level. To print each preset's level while balancing them, run `./build/Tests "[.levels]"`.

## License

Copyright © Tyler Teuber. All rights reserved. Third-party components are listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
