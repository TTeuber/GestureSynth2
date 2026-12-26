// Design tokens. Every colour, size and weight the UI draws with comes from
// here, so the whole look can be changed in one place.
//
// The system (adapted from the "forslike" design language, mixed with a vintage
// poly-synth panel): one flat warm-dark field, no boxes or borders; controls are
// pictures of their own value; the panel itself is drawn in a single neutral
// ("bone", like fader caps and silkscreen) and colour is reserved for meaning:
// a hue says which modulation source is moving something.

import { oklchToHex, type Oklch } from "./color";

export interface Hue {
  base: string;
  hover: string;
  drag: string;
  lite: string;
  dim: string;
}

export type SourceFamily = "env" | "lfo" | "perf" | "macro";

export interface Palette {
  key: string;
  label: string;
  bg: string;
  surface: string;
  overlay: string;
  ink: string;
  accent: string;
  bypass: string;
  /** Fills for controls (the "panel" colour) */
  panel: Hue;
  /** One hue per family of modulation sources */
  sources: Record<SourceFamily, Hue>;
  /** Soft bloom on live traces (scope, live curves), in reference units. 0 = flat. */
  glow: number;
}

function hue(l: number, c: number, h: number): Hue {
  const at = (dl: number, cm = 1) => oklchToHex({ l: l + dl, c: c * cm, h });
  return { base: at(0), hover: at(0.06), drag: at(0.12), lite: at(0.17, 0.85), dim: at(-0.34, 0.6) };
}

function solid(c: Oklch): string {
  return oklchToHex(c);
}

export const palettes: Palette[] = [
  {
    // Default: warm black panel, bone controls, vermilion envelopes (a nod to
    // the classic Roland look), steel-teal LFOs, moss for performance, violet macros.
    key: "panel",
    label: "panel",
    bg: solid({ l: 0.155, c: 0.008, h: 60 }),
    surface: solid({ l: 0.185, c: 0.01, h: 60 }),
    overlay: solid({ l: 0.235, c: 0.012, h: 60 }),
    ink: solid({ l: 0.87, c: 0.028, h: 82 }),
    accent: solid({ l: 0.84, c: 0.15, h: 78 }),
    bypass: solid({ l: 0.5, c: 0, h: 0 }),
    panel: hue(0.8, 0.03, 82),
    sources: {
      env: hue(0.66, 0.15, 33),
      lfo: hue(0.66, 0.09, 215),
      perf: hue(0.66, 0.1, 135),
      macro: hue(0.66, 0.11, 305),
    },
    glow: 5,
  },
  {
    // forslike's own default palette
    key: "cascade",
    label: "cascade",
    bg: "#090c0f",
    surface: "#0a1014",
    overlay: "#141c20",
    ink: "#a5b0b6",
    accent: "#e9c944",
    bypass: "#636363",
    panel: hue(0.72, 0.015, 230),
    sources: {
      env: hue(0.6, 0.08, 20),
      lfo: hue(0.6, 0.08, 240),
      perf: hue(0.6, 0.08, 150),
      macro: hue(0.6, 0.08, 320),
    },
    glow: 0,
  },
  {
    // Homage to the first Gesture Synth: phosphor-green traces on black
    key: "phosphor",
    label: "phosphor",
    bg: solid({ l: 0.14, c: 0.01, h: 160 }),
    surface: solid({ l: 0.17, c: 0.012, h: 160 }),
    overlay: solid({ l: 0.22, c: 0.014, h: 160 }),
    ink: solid({ l: 0.86, c: 0.09, h: 150 }),
    accent: solid({ l: 0.85, c: 0.14, h: 95 }),
    bypass: solid({ l: 0.48, c: 0, h: 0 }),
    panel: hue(0.8, 0.12, 150),
    sources: {
      env: hue(0.7, 0.13, 55),
      lfo: hue(0.7, 0.1, 210),
      perf: hue(0.7, 0.1, 300),
      macro: hue(0.7, 0.11, 0),
    },
    glow: 9,
  },
];

export const metrics = {
  refW: 1600,
  refH: 1000,
  unit: 8,
  stroke: 2.5,
  handle: 13,
  minHit: 30,
  rail: { width: 5, gap: 7, spacing: 8 },
  font: '"Geist Variable", Geist, system-ui, -apple-system, sans-serif',
  type: { numeral: 54, title: 22, value: 20, label: 17, small: 14 },
  weight: { numeral: 350, title: 600, value: 500, label: 500, small: 500 },
  opacity: {
    inactiveText: 0.45,
    track: 0.16,
    outline: 0.3,
    range: 0.3,
    fill: 0.22,
    unselected: 0.32,
    bypassed: 0.6,
    scrim: 0.6,
    readout: 0.7,
  },
  topBand: 60,
  gutter: 40,
  /** Space above a picture control for its name and readout */
  caption: 28,
  tile: { w: 80, h: 170 },
  dot: 5,
} as const;

export function sourceFamily(sourceKey: string): SourceFamily {
  if (sourceKey.startsWith("env")) return "env";
  if (sourceKey.startsWith("lfo")) return "lfo";
  if (sourceKey.startsWith("macro")) return "macro";
  return "perf";
}

let current: Palette = palettes[0];

export function theme(): Palette {
  return current;
}

export function setTheme(key: string): void {
  current = palettes.find((p) => p.key === key) ?? palettes[0];
}

export function sourceHue(sourceKey: string): Hue {
  return current.sources[sourceFamily(sourceKey)];
}
