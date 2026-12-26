# Changing things

Most changes touch one file. This page says which one.

| To change | Edit |
| --- | --- |
| Colours, or add a theme | `ui/src/themes.ts` |
| Where a control is, what it is called, which kind it is | `ui/src/layout.ts` |
| A parameter's range, default or name | `src/core/Params.h` |
| A factory preset | `presets/<name>.json` |
| What a control looks like | `ui/src/controls.ts` |
| The large pictures at the top | `ui/src/heroes.ts`, `ui/src/modpage.ts` |
| The sound of the oscillator, filter, envelopes, LFOs, arp or effects | the file of that name in `src/core` |
| The plugin's name, maker and version | the top of `CMakeLists.txt`, and `VERSION` |

## Seeing the page without a DAW

```sh
cd ui
npm ci
npm run dev        # then open http://localhost:5173/?demo
```

This runs the page in a browser against a stand-in for the synth, and reloads as you
type. It makes no sound. To see your edits in the real plugin as you type, build it with
`-DGS_UI_DEV=ON`, keep `npm run dev` running, and start the standalone app with
`GS2_UI_URL=http://localhost:5173`. Do not release a build made that way.

`npm run shots -- <folder> [theme]` takes a picture of every page.

## A new theme

Copy an entry in `themes.ts` and change the angles. Colours are OKLCH, so equal numbers
look equally bright. The rules that keep a theme readable are at the top of the file, and
`npm test` checks them.

## A new parameter

1. Add one line to `GS_PARAMS` in `src/core/Params.h`. Finish it with `.voice()` or
   `.global()` if sources may move it.
2. Use it in the engine.
3. Give it a place in `ui/src/layout.ts`.
4. Run `build/tools/gs_describe`, which rewrites the copy of the table that the page's
   tests and `npm run dev` use.

A test fails if you forget step 3 or 4. The host's automation list, the preset files,
undo and typing in values need nothing more.

**Once the synth is released, never rename or reuse an id.** Projects and presets are
stored under those ids. Adding parameters is always safe: anything missing from an older
project or preset takes its default.

## Presets

A preset lists only what differs from the defaults, in the units you see on screen:

```json
{
  "format": "gesture-synth-2",
  "version": 1,
  "name": "my bass",
  "category": "bass",
  "params": { "osc_sub": 0.6, "lp_cut": 220, "env2_d": 0.3 },
  "routes": [{ "from": "env2", "to": "lp_cut", "depth": 0.4 }]
}
```

To turn a sound you saved in the synth into a factory preset:

```sh
build/tools/gs_presets tidy "My Bass.gs2preset" presets/my-bass.json
```

`gs_presets render <folder>` plays every preset into a WAV file and prints how loud each
one is. The factory presets sit at about -19 LUFS, so that stepping through them does not
jump in level.

## How it fits together

```
src/core      The synth. Plain C++, no JUCE. Never allocates or locks while running.
src/plugin    JUCE around it: parameters, state, presets, MIDI, the window, the app.
ui            The page inside the window: TypeScript and SVG, no framework.
presets       Factory presets, built into the plugin.
tests, tools  Tests for all of it, a benchmark, and the two tools above.
```

**The engine** works in ticks of 16 samples (at 48 kHz). On each tick it reads the
sources, applies the routes in the 0 to 1 space of each control, and sets where every
voice should be by the end of the tick. Audio inside the tick ramps between those points.
Voices run at twice the sample rate, and the sum is filtered back down before the effects.

**The page and the plugin** talk over one channel called `gs`, in small messages that each
have a type `t`. The page sends edits, such as `{ t: 'set', i: 12, v: 0.5 }`. The plugin
sends `boot` once, then `patch` when a whole sound changes, `params` when the host moves
something, and `meters` up to 60 times a second. `ui/src/state.ts` and
`src/plugin/Editor.cpp` are the two ends, and `ui/src/dev/mock.ts` plays the plugin's part
in the browser.

**The page knows nothing about the parameters** beyond their ids: ranges, names and units
arrive in `boot`. The few formulas it repeats in order to draw the filter, envelopes and
LFOs are checked against numbers written by the C++ engine (`ui/test/engine.json`).

**Undo** keeps whole sounds, not edits. Anything that finishes an edit calls
`Processor::commit()`.

## Tests

```sh
ctest --test-dir build -C Release      # the engine and the plugin
cd ui && npm test                      # the page's formulas, layout and themes
npm run gestures                       # plays the page with a mouse, in your own Chrome
```

`gs_benchmark` prints how much of one processor core the engine uses.
