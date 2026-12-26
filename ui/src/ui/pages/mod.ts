// Mod: the LFO shape editor and the four envelopes. Each source's controls
// are drawn in that source's hue.

import { sourceHue } from "../../theme/tokens";
import { Caption, PenDot, Picker, Stepper, Toggle } from "../controls/basic";
import { EnvView } from "../controls/env-view";
import { LfoPresetButton, LfoView, lfoPresets } from "../controls/lfo-view";
import { Tile } from "../controls/tile";
import { Page, Switcher, TabRow } from "../panels/layout";
import { ui } from "../state";

function lfoControls(l: number): Page {
  const k = (s: string) => `lfo${l + 1}${s}`;
  const hue = () => sourceHue(`lfo${l + 1}`);
  const p = new Page();
  const y = 452;
  const rate = p.put(new Tile(k("Rate"), "rate"), 40, y, 80, 170);
  rate.activeWhen = () => ui.store.plain(k("Sync")) < 0.5;
  p.put(new Toggle(k("Sync"), "sync", hue), 150, y, 100, 30);
  p.put(new Stepper(k("Div"), "division", hue), 150, y + 56, 110, 70);
  p.put(new Picker(k("Mode"), undefined, hue), 300, y, 240, 70);
  p.put(new Picker(k("Trig"), undefined, hue), 300, y + 96, 240, 70);
  p.put(new PenDot(k("Delay"), "fade in", hue), 590, y, 150, 50);
  p.put(new PenDot(k("Phase"), "phase", hue), 590, y + 64, 150, 50);
  p.put(new Toggle(k("Global"), "one for all voices", hue), 590, y + 136, 160, 30);
  return p;
}

function envControls(e: number): Page {
  const k = (s: string) => `env${e + 1}${s}`;
  const hue = () => sourceHue(`env${e + 1}`);
  const p = new Page();
  p.put(new EnvView(e, e === 0 ? "env 1 · amp" : `env ${e + 1}`), 820, 126, 740, 290);
  const y = 452;
  p.put(new PenDot(k("AttackCurve"), "attack curve", hue), 820, y, 170, 50);
  p.put(new PenDot(k("DecayCurve"), "decay curve", hue), 1020, y, 170, 50);
  p.put(new PenDot(k("ReleaseCurve"), "release curve", hue), 1220, y, 170, 50);
  return p;
}

export function modPage(): Page {
  const p = new Page();

  // LFOs (left)
  p.put(
    new TabRow(
      ["lfo 1", "lfo 2", "lfo 3", "lfo 4"],
      () => ui.editorLfo,
      (i) => (ui.editorLfo = i),
      (i) => sourceHue(`lfo${i + 1}`),
    ),
    40,
    78,
    400,
    34,
  );
  p.put(
    new LfoView(
      () => ui.editorLfo,
      () => `lfo ${ui.editorLfo + 1}`,
    ),
    40,
    126,
    560,
    290,
  );
  lfoPresets.forEach((preset, i) => p.put(new LfoPresetButton(() => ui.editorLfo, preset), 630, 158 + i * 43, 110, 38));
  const lfos = p.put(new Switcher(() => ui.editorLfo), 0, 0, 1600, 1000);
  for (let l = 0; l < 4; l++) lfos.add(lfoControls(l));

  // Envelopes (right)
  p.put(
    new TabRow(
      ["env 1", "env 2", "env 3", "env 4"],
      () => ui.editorEnv,
      (i) => (ui.editorEnv = i),
      (i) => sourceHue(`env${i + 1}`),
    ),
    820,
    78,
    400,
    34,
  );
  const envs = p.put(new Switcher(() => ui.editorEnv), 0, 0, 1600, 1000);
  for (let e = 0; e < 4; e++) envs.add(envControls(e));

  p.put(new Caption("drag a source from the strip below onto any control to modulate it. click a source to see what it moves."), 820, 600, 740, 20);
  return p;
}
