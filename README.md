<img src="assets/icon.svg" width="64" height="64" alt="">

# Gesture Synth 2

A polyphonic synth where you patch by hand: pick up an LFO, an envelope, a macro or your
own playing from the bottom of the window, drop it on whatever it should move, and keep
dragging to set how much.

![The synth page](assets/screenshot.png)

Runs as VST3, CLAP, AU and a standalone app, on macOS, Windows and Linux.

## What is in it

- **One oscillator with a lot of character**: saw, pulse, sub and noise that share a
  phase, so they mix like a single thick wave. Stack up to 8 per note.
- **A warm filter**: resonant 12 or 24 dB low-pass with drive, plus a high-pass.
- **Four envelopes and four LFOs.** Draw any LFO shape you like, or switch it to
  sample and hold or to a slow random drift.
- **Four macros** you can name, on every page and in your DAW's automation.
- **Your hands**: velocity, key, wheel, bend, pressure, slide and expression are all
  things you can drag onto a control. MPE controllers work per note.
- **An arpeggiator** with seven orders, swing, and 16 steps you paint with one stroke.
- **Chorus, delay and reverb**: a chorus in the style of the early eighties, a tape-ish
  delay, and a long, moving reverb.
- **52 presets**, five colour themes, and a window that scales to any size.

## Playing it

| To do this | Do this |
| --- | --- |
| Move a control with something | Drag a source from the strip and drop it on the control |
| Set how much while you drop | Hold still over the control for a moment, then move up or down |
| See and change everything a source moves | Click the source. Now dragging a control sets the amount. Click it again, or press Esc, to let go |
| See what moves a control | Look for the thin coloured line beside it, or right-click it |
| Undo a connection | Double-click the control while its source is selected |
| Edit a source | Double-click it, or open the **mod** page |
| Change a value finely | Hold Shift while dragging |
| Type a value | Click a control and type a number, then Enter |
| Reset a control | Double-click it |
| Name a macro | Right-click it |
| Undo, redo, save | Ctrl or Cmd with Z, Shift-Z and S |

The pictures at the top of each page are controls too: drag the corner of the filter, the
corners of the envelope, or paint across the arp steps.

The keys at the bottom of the window play like an MPE controller. Press nearer the front
edge to play harder, slide sideways to bend, and slide up for pressure. In the
standalone app, the letters A to ; play notes, and Z and X change octave.

Your presets are plain text files. **Open preset folder** in the preset browser shows you
where they are.

## Building it

You need CMake 3.25, Node.js 20 or later, and a C++20 compiler (Xcode, Visual Studio 2022,
or GCC 12 / Clang 15). Everything else is downloaded.

```sh
cmake -B build
cmake --build build --config Release --parallel
```

The results are in `build/src/plugin/GestureSynth2_artefacts/Release`. Add
`-DGS_INSTALL=ON` to the first line to also copy the plugins to where your DAW looks for
them.

On Linux, first install JUCE's
[usual packages](https://github.com/juce-framework/JUCE/blob/master/docs/Linux%20Dependencies.md),
including `libwebkit2gtk-4.1-dev`. On Windows, the window needs Microsoft's WebView2
Runtime, which Windows 11 and up-to-date Windows 10 already have.

To change how it looks, sounds or is laid out, start with
[docs/changing-things.md](docs/changing-things.md). To make installers, see
[docs/releasing.md](docs/releasing.md).
