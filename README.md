# Gesture Synth 2

A polyphonic synth that you play with gestures. It is built on a warm, Juno-style voice: one DCO with saw, pulse and sub, a high-pass filter, a resonant ladder filter, and chorus. Each control is a small picture of its sound, and you drag on that picture to change it. To modulate something, drag a source such as an envelope, LFO, macro or your MPE pressure onto it. You can see what is moving the sound while it plays.

> **Status: in development.** The plugin builds, loads and shows its interface, but the sound engine is still being written. There are no releases yet.

## What it will do

- **Voice**: one DCO per voice with up to 8 unison voices (detune and stereo spread), a blendable saw/pulse, PWM, a sub oscillator, noise, and analog-style drift.
- **Filters**: a 24 dB/12 dB resonant low-pass with drive and key tracking, plus a gentle high-pass.
- **Modulation**: 4 envelopes and 4 LFOs. LFOs can use a drawn shape, sample & hold, or smooth random drift. There are also velocity, key, random, mod wheel, pitch bend, aftertouch, MPE slide and pressure, and 4 macros. Any source can modulate any knob, with up to 64 routings.
- **Play**: poly / mono / legato modes, glide, an arpeggiator that syncs to the host, and full MPE.
- **Effects**: Juno-style chorus, a tape/BBD-style delay with wow and ping-pong, and a lush reverb.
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

- `http://localhost:5173/?demo` runs the UI against a simulated engine in any browser.
- To drive a real plugin from the dev server, launch a non-release build with `GS2_UI_DEV_URL=http://localhost:5173`. The plugin then loads the live UI with hot reload.

## License

Copyright © Tyler Teuber. All rights reserved. Third-party components are listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
