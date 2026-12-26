// Parameter maths. Must match source/engine/Params.cpp and dsp/Math.h.

import type { ParamSpec } from "./types";

export function clamp(x: number, lo: number, hi: number): number {
  return x < lo ? lo : x > hi ? hi : x;
}

export function toPlain(s: ParamSpec, norm: number): number {
  const n = clamp(norm, 0, 1);
  let v: number;
  switch (s.mapping) {
    case "log":
      v = s.min * Math.pow(s.max / s.min, n);
      break;
    case "pow":
      v = s.min + (s.max - s.min) * Math.pow(n, s.curve);
      break;
    default:
      v = s.min + (s.max - s.min) * n;
  }
  return s.kind === "float" ? v : Math.round(v);
}

export function toNorm(s: ParamSpec, plain: number): number {
  const v = clamp(plain, s.min, s.max);
  if (s.max <= s.min) return 0;
  switch (s.mapping) {
    case "log":
      return Math.log(v / s.min) / Math.log(s.max / s.min);
    case "pow":
      return Math.pow((v - s.min) / (s.max - s.min), 1 / s.curve);
    default:
      return (v - s.min) / (s.max - s.min);
  }
}

/** Snap a normalised value to the nearest valid step of a discrete parameter */
export function snapNorm(s: ParamSpec, norm: number): number {
  if (s.kind === "float") return clamp(norm, 0, 1);
  return toNorm(s, toPlain(s, norm));
}

export function defaultNorm(s: ParamSpec): number {
  return toNorm(s, s.def);
}

/** Ranges centred on zero (pan, tune, curves) fill from the middle; dB levels do not */
export function isBipolarRange(s: ParamSpec): boolean {
  return s.min < 0 && s.max > 0 && s.unit !== "db";
}

/** Envelope / LFO segment curve, identical to gs2::dsp::bendCurve */
export function bendCurve(t: number, bend: number): number {
  if (Math.abs(bend) < 1e-3) return t;
  const q = Math.exp(-bend * 3.5);
  return t / (t + q * (1 - t));
}

function trimZeros(s: string): string {
  return s.includes(".") ? s.replace(/\.?0+$/, "") : s;
}

/** Short readout for the panel. Numbers follow the panel's terse style. */
export function formatValue(s: ParamSpec, plain: number): string {
  switch (s.kind) {
    case "bool":
      return plain >= 0.5 ? "on" : "off";
    case "choice":
      return s.choices[Math.round(plain)] ?? "";
    case "int":
      if (s.unit === "st") return `${Math.round(plain)} st`;
      return `${Math.round(plain)}`;
  }
  switch (s.unit) {
    case "%":
      return `${Math.round(plain * 100)}`;
    case "hz":
      if (plain >= 1000) return `${trimZeros((plain / 1000).toFixed(plain >= 10000 ? 1 : 2))}k`;
      if (plain >= 100) return `${Math.round(plain)}`;
      if (plain >= 10) return trimZeros(plain.toFixed(1));
      return trimZeros(plain.toFixed(2));
    case "ms":
      return plain >= 1000 ? `${trimZeros((plain / 1000).toFixed(2))} s` : `${Math.round(plain)} ms`;
    case "s":
      if (plain < 1) return `${Math.round(plain * 1000)} ms`;
      return `${trimZeros(plain.toFixed(plain >= 10 ? 1 : 2))} s`;
    case "db":
      return `${plain > 0 ? "+" : ""}${plain.toFixed(1)}`;
    case "st": {
      const r = Math.round(plain * 10) / 10;
      return `${r > 0 ? "+" : ""}${trimZeros(r.toFixed(1))} st`;
    }
    case "ct":
      return `${plain > 0 ? "+" : ""}${Math.round(plain)} ct`;
    case "bpm":
      return `${Math.round(plain)}`;
    default:
      if (s.min < 0) return `${plain > 0 ? "+" : ""}${Math.round(plain * 100)}`;
      return trimZeros(plain.toFixed(2));
  }
}

/** Parse text typed into a control. Returns null if unparseable. */
export function parseValue(s: ParamSpec, text: string): number | null {
  const t = text.trim().toLowerCase();
  if (s.kind === "bool") return ["on", "1", "true", "yes"].includes(t) ? 1 : 0;
  if (s.kind === "choice") {
    const i = s.choices.findIndex((c) => c.toLowerCase() === t);
    if (i >= 0) return i;
  }
  const n = parseFloat(t);
  if (Number.isNaN(n)) return null;
  let v = n;
  if (s.unit === "hz" && t.includes("k")) v *= 1000;
  if (s.unit === "s" && t.includes("ms")) v /= 1000;
  if (s.unit === "ms" && /\ds\b|\ds$/.test(t) && !t.includes("ms")) v *= 1000;
  if (s.unit === "%") v /= 100;
  if (s.unit === "" && s.min < 0 && Math.abs(v) > 1) v /= 100;
  return clamp(s.kind === "float" ? v : Math.round(v), s.min, s.max);
}
