import { describe, expect, it } from 'vitest';
import params from '../src/dev/params.json';
import { curve, divisionBeats, format, fromNorm, noteName, type ParamInfo, parse, type Point, routeOffset, routeRange, shapeAt, sources, toNorm } from '../src/maths';
import engine from './engine.json';

const list = params as ParamInfo[];
const find = (id: string) => list.find((p) => p.id === id)!;
const close = (a: number, b: number) => expect(Math.abs(a - b)).toBeLessThanOrEqual(Math.abs(b) * 2e-4 + 2e-4);

describe('the page does the same sums as the engine', () => {
  it('maps every parameter the same way', () => {
    for (const p of list) (engine.values as Record<string, number[]>)[p.id].forEach((v, i) => close(fromNorm(p, i / 8), v));
  });
  it('maps back again', () => {
    for (const p of list) for (const v of [p.min, p.def, p.max]) close(fromNorm(p, toNorm(p, v)), v);
  });
  it('bends curves the same way', () => {
    for (const [t, c, v] of engine.curve) close(curve(t, c), v);
  });
  it('reads lfo shapes the same way', () => {
    const sine: Point[] = [[0, 0.5, 0.28], [0.25, 1, -0.28], [0.5, 0.5, 0.28], [0.75, 0, -0.28], [1, 0.5, 0]];
    engine.sine.forEach((v, i) => close(shapeAt(sine, i / 16), v));
  });
  it('lists the same sources in the same order', () => {
    expect(sources.map((s) => [s.id, s.bipolar])).toEqual(engine.sources);
  });
  it('works out routes the same way, and keeps them inside the range it draws', () => {
    for (const [from, to, depth, bipolar, value, offset] of engine.routes as Array<[string, string, number, boolean, number, number]>) {
      const route = { from, to, depth, bipolar };
      const got = routeOffset(route, find(to), value);
      close(got, offset);
      const [lo, hi] = routeRange(route, find(to));
      expect(got).toBeGreaterThanOrEqual(lo - 1e-6);
      expect(got).toBeLessThanOrEqual(hi + 1e-6);
    }
  });
  it('agrees on tempo divisions', () => divisionBeats.forEach((b, i) => close(b, engine.divisions[i])));
});

describe('text', () => {
  const shown = (id: string, v: number) => format(find(id), toNorm(find(id), v));
  it('keeps numbers short', () => {
    expect(shown('lp_cut', 12000)).toBe('12k');
    expect(shown('lp_cut', 1440)).toBe('1.4k');
    expect(shown('lp_cut', 440)).toBe('440');
    expect(shown('lfo1_rate', 0.25)).toBe('0.25');
    expect(shown('env1_a', 0.003)).toBe('3');
    expect(shown('env1_a', 1.5)).toBe('1.5s');
    expect(shown('amp_pan', -0.5)).toBe('-50');
    expect(shown('osc_tune', 7)).toBe('7');
    expect(shown('dly_div', 8)).toBe('1/8d');
  });
  it('reads back whatever it shows', () => {
    for (const p of list) {
      if (p.kind === 'toggle') continue;
      for (const n of [0, 0.3, 0.71, 1]) {
        const once = format(p, n);
        const back = parse(p, once);
        expect(back, `${p.id} "${once}"`).not.toBeNull();
        expect(format(p, back!), p.id).toBe(once);
      }
    }
  });
  it('turns down nonsense', () => {
    expect(parse(find('lp_cut'), 'loud')).toBeNull();
    expect(parse(find('arp_mode'), 'sideways')).toBeNull();
  });
  it('names notes the way most hosts do', () => expect(noteName(60)).toBe('c4'));
});
