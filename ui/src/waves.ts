import { clamp, curve, fromNorm, lerp } from './maths';
import { info, live, norm, value } from './state';

// What the hero displays draw: the same maths as src/core, without the band-limiting.

type Read = (id: string) => number; // a parameter's 0..1 value, with or without modulation
export const still: Read = norm;
export const moving: Read = live;
const real = (read: Read, id: string) => fromNorm(info(id), read(id));

const saw = (p: number) => 2 * p - 1;
const square = (p: number) => (p < 0.5 ? 1 : -1);
const sine = (p: number) => Math.sin(2 * Math.PI * p);
const triangle = (p: number) => (p < 0.25 ? 4 * p : p < 0.75 ? 2 - 4 * p : 4 * p - 4);
export function subWave(p: number, shape: number): number {
  const s = shape * 3;
  if (s <= 1) return lerp(sine(p), triangle(p), s);
  if (s <= 2) return lerp(triangle(p), square(p), s - 1);
  return lerp(square(p), -saw(p), s - 2);
}
const hash = (i: number) => {
  const x = Math.sin(i * 127.1 + 311.7) * 43758.5453;
  return 2 * (x - Math.floor(x)) - 1;
};

/** The oscillator mix at a position in cycles, as a height from 0 to 1. */
export function oscillator(read: Read): (cycles: number, i: number) => number {
  const s = read('osc_saw');
  const p = read('osc_pulse');
  const sub = read('osc_sub');
  const noise = read('osc_noise');
  const width = real(read, 'osc_pw');
  const shape = read('osc_shape');
  const tone = read('osc_tone');
  const total = s + p + sub + noise;
  const size = Math.min(1, total) ** 0.6;
  const scale = 1 / Math.max(1, total * 0.8);
  return (cycles, i) => {
    const phase = cycles - Math.floor(cycles);
    const half = cycles / 2 - Math.floor(cycles / 2);
    const rough = lerp((hash(i >> 2) + hash((i >> 2) + 1)) / 2, hash(i), tone);
    const v = scale * (s * saw(phase) + p * (phase < width ? 1 : -1) + sub * subWave(half, shape) + noise * rough);
    return size * clamp(0.5 + 0.48 * v);
  };
}

/** Level in decibels of everything between the oscillator and the amplifier. */
export function filterResponse(read: Read): (hz: number) => number {
  const cut = real(read, 'lp_cut');
  const hp = real(read, 'hp_cut');
  const r = read('lp_res');
  const k = 4.25 * (1 - (1 - r) * (1 - 0.35 * r));
  const makeUp = 1 + 0.35 * k;
  const twoPole = value('lp_slope') < 0.5;
  return (hz) => {
    // One stage is 1 / (1 + jw); the loop is that to the fourth, fed back k times.
    const w = hz / cut;
    const mag = 1 / Math.sqrt(1 + w * w);
    const phase = -Math.atan(w);
    const loopRe = 1 + k * mag ** 4 * Math.cos(4 * phase);
    const loopIm = k * mag ** 4 * Math.sin(4 * phase);
    const low = (mag ** (twoPole ? 2 : 4) / Math.hypot(loopRe, loopIm)) * makeUp;
    const h = hz / hp;
    const high = (h * h) / Math.sqrt(1 + h ** 4);
    return 20 * Math.log10(Math.max(1e-6, low * high));
  };
}
export const kLowest = 20;
export const kHighest = 20000;
export const hzAt = (t: number) => kLowest * (kHighest / kLowest) ** t;
export const atHz = (hz: number) => Math.log(hz / kLowest) / Math.log(kHighest / kLowest);
export const heightOfDb = (db: number) => clamp((db + 40) / 62);

/** An envelope drawn with room for its stages: where each one ends, 0..1 across. */
export function envStages(n: number): { a: number; d: number; s: number; r: number; sus: number } {
  const span = (part: string) => 0.03 + 0.25 * norm(`env${n}_${part}`);
  const a = span('a');
  const d = a + span('d');
  const s = d + 0.13;
  return { a, d, s, r: s + span('r'), sus: norm(`env${n}_s`) };
}
export function envAt(n: number, t: number): number {
  const e = envStages(n);
  const bend = (part: string) => value(`env${n}_${part}`);
  if (t < e.a) return curve(t / e.a, bend('ac'));
  if (t < e.d) return lerp(1, e.sus, curve((t - e.a) / (e.d - e.a), bend('dc')));
  if (t < e.s) return e.sus;
  if (t < e.r) return lerp(e.sus, 0, curve((t - e.s) / (e.r - e.s), bend('rc')));
  return 0;
}
/** Where a running envelope is on that drawing. */
export function envPosition(n: number, stage: number, progress: number): number {
  const e = envStages(n);
  return [0, lerp(0, e.a, progress), lerp(e.a, e.d, progress), lerp(e.d, e.s, 0.5), lerp(e.s, e.r, progress)][stage] ?? 0;
}

/** Samples a function of 0..1 across a box, bottom-left origin, ready for line(). */
export function trace(x: number, y: number, w: number, h: number, steps: number, f: (t: number, i: number) => number): Array<[number, number]> {
  const out: Array<[number, number]> = [];
  for (let i = 0; i <= steps; i++) out.push([x + (w * i) / steps, y + h * (1 - f(i / steps, i))]);
  return out;
}
