// Value mappings and curves. These mirror src/core (Params.h, Maths.h, Modulation.h),
// so what the page draws is what the engine plays. Tested against it in ui/test.

export type Kind = 'linear' | 'log' | 'power' | 'integer' | 'choice' | 'toggle';
export type Unit = 'none' | 'percent' | 'bipolar' | 'hertz' | 'seconds' | 'semitones' | 'beats';

export interface ParamInfo {
  id: string;
  label: string;
  name: string;
  kind: Kind;
  unit: Unit;
  min: number;
  max: number;
  def: number;
  shape?: number;
  mod?: boolean; // can be modulated
  squared?: boolean; // modulation depth is squared
  choices?: string[];
}

export const clamp = (x: number, lo = 0, hi = 1) => Math.min(hi, Math.max(lo, x));
export const lerp = (a: number, b: number, t: number) => a + (b - a) * t;

export function fromNorm(p: ParamInfo, n: number): number {
  n = clamp(n);
  switch (p.kind) {
    case 'linear':
      return p.min + (p.max - p.min) * n;
    case 'log':
      return p.min * Math.pow(p.max / p.min, n);
    case 'power':
      return p.min + (p.max - p.min) * Math.pow(n, p.shape ?? 1);
    case 'integer':
    case 'choice':
      return Math.round(p.min + (p.max - p.min) * n);
    case 'toggle':
      return n >= 0.5 ? 1 : 0;
  }
}

export function toNorm(p: ParamInfo, v: number): number {
  v = clamp(v, p.min, p.max);
  if (p.kind === 'log') return Math.log(v / p.min) / Math.log(p.max / p.min);
  if (p.kind === 'power') return Math.pow((v - p.min) / (p.max - p.min), 1 / (p.shape ?? 1));
  return (v - p.min) / (p.max - p.min);
}

/** 0 and 1 stay put; positive c starts fast and settles, negative starts slow. */
export function curve(t: number, c: number): number {
  const k = c * 6;
  if (Math.abs(k) < 0.01) return t;
  return (1 - Math.exp(-k * t)) / (1 - Math.exp(-k));
}

export type Point = [x: number, y: number, c: number];

export function shapeAt(points: Point[], phase: number): number {
  for (let i = 0; i + 1 < points.length; i++) {
    const [ax, ay, ac] = points[i];
    const [bx, by] = points[i + 1];
    if (phase < bx || i + 2 === points.length) {
      const width = bx - ax;
      return lerp(ay, by, curve(width > 1e-6 ? clamp((phase - ax) / width) : 1, ac));
    }
  }
  return 0.5;
}

export interface Route {
  from: string;
  to: string;
  depth: number;
  bipolar: boolean;
  bypassed?: boolean;
}

export interface SourceInfo {
  id: string;
  label: string;
  bipolar: boolean;
  hue: Hue;
}

export type Hue = 'osc' | 'filter' | 'env' | 'lfo' | 'you';

const source = (id: string, label: string, bipolar: boolean, hue: Hue): SourceInfo => ({ id, label, bipolar, hue });

/** In the engine's order (Modulation.h). */
export const sources: SourceInfo[] = [
  ...[1, 2, 3, 4].map((n) => source(`lfo${n}`, `lfo ${n}`, true, 'lfo')),
  ...[1, 2, 3, 4].map((n) => source(`env${n}`, `env ${n}`, false, 'env')),
  ...[1, 2, 3, 4].map((n) => source(`macro${n}`, `mac ${n}`, false, 'you')),
  source('velocity', 'vel', false, 'you'),
  source('key', 'key', true, 'you'),
  source('wheel', 'wheel', false, 'you'),
  source('bend', 'bend', true, 'you'),
  source('pressure', 'press', false, 'you'),
  source('slide', 'slide', false, 'you'),
  source('expression', 'expr', false, 'you'),
  source('random', 'rand', true, 'you'),
];
export const sourceIndex = new Map(sources.map((s, i) => [s.id, i]));

/** What a route adds to its destination, in 0..1 space, for a source value. */
export function routeOffset(route: Route, info: ParamInfo, value: number): number {
  const natural = sources[sourceIndex.get(route.from) ?? 0].bipolar;
  let v = value;
  if (natural && !route.bipolar) v = v * 0.5 + 0.5;
  else if (!natural && route.bipolar) v = v * 2 - 1;
  return v * (info.squared ? route.depth * Math.abs(route.depth) : route.depth);
}

/** The lowest and highest a route can push its destination by. */
export function routeRange(route: Route, info: ParamInfo): [number, number] {
  const d = info.squared ? route.depth * Math.abs(route.depth) : route.depth;
  return route.bipolar ? [-Math.abs(d), Math.abs(d)] : [Math.min(0, d), Math.max(0, d)];
}

//------------------------------------------------------------------------------
// Text

export function format(p: ParamInfo, n: number): string {
  const v = fromNorm(p, n);
  switch (p.kind) {
    case 'choice':
      return p.choices?.[v] ?? '';
    case 'toggle':
      return v ? 'on' : 'off';
    case 'integer':
      return String(v);
  }
  switch (p.unit) {
    case 'percent':
    case 'bipolar':
      return String(Math.round(v * 100) || 0);
    case 'hertz':
      if (v >= 9950) return `${Math.round(v / 1000)}k`;
      if (v >= 1000) return `${(v / 1000).toFixed(1)}k`;
      return v >= 9.95 ? String(Math.round(v)) : v.toFixed(v < 1 ? 2 : 1);
    case 'seconds':
      if (v >= 0.9995) return `${v.toFixed(v < 9.95 ? 1 : 0)}s`;
      return String(Math.round(v * 1000));
    case 'semitones':
      return Math.abs(v - Math.round(v)) < 0.005 ? String(Math.round(v) || 0) : v.toFixed(1);
  }
  return String(Math.round(v));
}

/** Reads what someone typed into a control. Returns 0..1, or null if it makes no sense. */
export function parse(p: ParamInfo, text: string): number | null {
  const t = text.trim().toLowerCase();
  if (p.kind === 'choice') {
    const i = p.choices?.indexOf(t) ?? -1;
    return i >= 0 ? toNorm(p, i) : null;
  }
  const match = /^([+-]?\d*\.?\d+)\s*(k|ms|s)?/.exec(t);
  if (!match) return null;
  let v = Number(match[1]);
  if (p.unit === 'percent' || p.unit === 'bipolar') v /= 100;
  if (p.unit === 'hertz' && match[2] === 'k') v *= 1000;
  if (p.unit === 'seconds' && match[2] !== 's') v /= 1000;
  return toNorm(p, v);
}

const noteNames = ['c', 'c#', 'd', 'd#', 'e', 'f', 'f#', 'g', 'g#', 'a', 'a#', 'b'];
export const noteName = (n: number) => `${noteNames[n % 12]}${Math.floor(n / 12) - 1}`;

/** Beats per cycle for each entry of the division lists (Params.h). */
export const divisionBeats = [16, 8, 4, 3, 2, 1.5, 4 / 3, 1, 0.75, 2 / 3, 0.5, 0.375, 1 / 3, 0.25, 1 / 6, 0.125];
