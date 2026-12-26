import { curve, fromNorm, type ParamInfo, type Point, type Route, routeOffset, shapeAt, sourceIndex, sources, toNorm } from '../maths';
import type { Backend, Message } from '../state';
import params from './params.json';

// A stand-in for the synth, for working on the page in a browser: `npm run dev`.
// It makes no sound. It answers every message, and moves the meters as if it did.

const list = params as ParamInfo[];
const at = new Map(list.map((p, i) => [p.id, i]));
const sine: Point[] = [[0, 0.5, 0.28], [0.25, 1, -0.28], [0.5, 0.5, 0.28], [0.75, 0, -0.28], [1, 0.5, 0]];

export function mockBackend(): Backend {
  let handler: (message: any) => void = () => {};
  const values = list.map((p) => toNorm(p, p.def));
  const put = (id: string, v: number) => (values[at.get(id)!] = toNorm(list[at.get(id)!], v));
  let routes: Route[] = [{ from: 'wheel', to: 'vib_depth', depth: 0.55, bipolar: false }];
  const shapes = [sine, sine, sine, sine];
  const macros = ['', '', '', ''];
  let presets = ['init', 'dream pwm', 'acid squelch', 'glass air', 'poly brass'].map((name, i) => ({
    id: `factory/${name.replace(' ', '-')}`, name, category: ['templates', 'pads', 'bass', 'pads', 'leads'][i], factory: true,
  }));
  let preset = presets[1];

  // ?demo fills in a patch with something going on, for screenshots
  if (new URLSearchParams(location.search).has('demo')) {
    put('osc_pulse', 0.55); put('osc_sub', 0.3); put('osc_pw', 0.32); put('lp_cut', 1400); put('lp_res', 0.45); put('hp_cut', 60);
    put('env1_a', 0.35); put('env1_r', 1.4); put('macro1', 0.4); put('macro2', 0.75);
    put('cho_mode', 1); put('dly_on', 1); put('rev_on', 1); put('rev_decay', 6); put('uni_count', 3);
    put('arp_on', 1); put('arp_steps', 12); put('arp_mode', 2);
    [1, 0.4, 0.7, 0, 0.9, 0.5, 0.3, 1, 0, 0.6, 0.8, 0.45].forEach((v, i) => put(`arp_s${i + 1}`, v));
    put('lfo2_mode', 1); put('lfo3_mode', 2);
    routes = [
      ...routes,
      { from: 'lfo1', to: 'osc_pw', depth: 0.3, bipolar: true },
      { from: 'env2', to: 'lp_cut', depth: 0.35, bipolar: false },
      { from: 'macro1', to: 'lp_cut', depth: 0.3, bipolar: false },
      { from: 'macro1', to: 'lp_res', depth: 0.25, bipolar: false },
      { from: 'slide', to: 'osc_shape', depth: -0.4, bipolar: false },
      { from: 'velocity', to: 'amp_level', depth: 0.2, bipolar: false },
      { from: 'macro2', to: 'rev_mix', depth: 0.4, bipolar: false },
      { from: 'lfo3', to: 'dly_time', depth: 0.05, bipolar: true },
      { from: 'key', to: 'lp_cut', depth: 0.2, bipolar: true, bypassed: true },
    ];
    macros[0] = 'bright';
    macros[1] = 'space';
  }

  const history: string[] = [];
  let now = snapshot();
  function snapshot(): string {
    return JSON.stringify({ values, routes, shapes, macros });
  }
  const future: string[] = [];
  function commit(): void {
    const next = snapshot();
    if (next === now) return;
    history.push(now);
    future.length = 0;
    now = next;
  }
  function restore(from: string[], to: string[]): void {
    const s = from.pop();
    if (!s) return;
    to.push(now);
    now = s;
    const p = JSON.parse(s);
    values.splice(0, values.length, ...p.values);
    routes = p.routes;
    shapes.splice(0, 4, ...p.shapes);
    macros.splice(0, 4, ...p.macros);
    handler({ t: 'patch', ...patch() });
  }
  const patch = () => ({ ...preset, values: [...values], routes, shapes: [...shapes], macros: [...macros], edited: history.length > 0, undo: history.length > 0, redo: future.length > 0 });

  const held = new Map<number, number>(); // note to start time
  const meter = new Array(sources.length).fill(0) as number[];
  let released = -100;
  let last = 60;

  const seconds = () => performance.now() / 1000;
  const v = (id: string) => fromNorm(list[at.get(id)!], values[at.get(id)!]);

  function tick(): void {
    const t = seconds();
    const phases = [1, 2, 3, 4].map((n) => (t * v(`lfo${n}_rate`)) % 1);
    phases.forEach((phase, i) => {
      const mode = v(`lfo${i + 1}_mode`);
      const step = Math.floor(t * v(`lfo${i + 1}_rate`));
      const random = (k: number) => Math.sin((step + k) * 91.7 + i) * Math.cos((step + k) * 13.1);
      meter[i] = mode === 0 ? shapeAt(shapes[i], phase) * 2 - 1 : mode === 1 ? random(0) : random(0) + (random(1) - random(0)) * (0.5 - 0.5 * Math.cos(Math.PI * phase));
    });
    const start = held.size ? Math.max(...held.values()) : null;
    const stages = [0, 0, 0, 0];
    const progress = [0, 0, 0, 0];
    for (let n = 1; n <= 4; n++) {
      const [a, d, s, r] = ['a', 'd', 's', 'r'].map((p) => v(`env${n}_${p}`));
      let e = 0;
      if (start !== null) {
        const age = t - start;
        if (age < a) [e, stages[n - 1], progress[n - 1]] = [curve(age / a, v(`env${n}_ac`)), 1, age / a];
        else if (age < a + d) [e, stages[n - 1], progress[n - 1]] = [1 + (s - 1) * curve((age - a) / d, v(`env${n}_dc`)), 2, (age - a) / d];
        else [e, stages[n - 1]] = [s, 3];
      } else if (t - released < r) [e, stages[n - 1], progress[n - 1]] = [s * (1 - curve((t - released) / r, v(`env${n}_rc`))), 4, (t - released) / r];
      meter[3 + n] = e;
      meter[7 + n] = v(`macro${n}`);
    }
    const sounding = stages[0] > 0;
    meter[sourceIndex.get('key')!] = sounding ? (last - 60) / 60 : 0;
    const mod = list.flatMap((p, i) =>
      p.mod ? [Math.min(1, Math.max(0, values[i] + routes.filter((r) => r.to === p.id && !r.bypassed).reduce((sum, r) => sum + routeOffset(r, p, meter[sourceIndex.get(r.from)!]), 0)))] : [],
    );
    const notes = [0, 0, 0, 0];
    for (const n of held.keys()) notes[n >> 5] |= 1 << (n & 31);
    const level = sounding ? meter[4] * 0.5 : 0;
    handler({
      t: 'meters', m: mod, s: meter, lfo: phases, stage: stages, prog: progress, notes, peak: [level, level * 0.9],
      arp: v('arp_on') && held.size ? Math.floor(t * 8) % v('arp_steps') : -1, voices: held.size || (sounding ? 1 : 0), host: false,
    });
    requestAnimationFrame(tick);
  }

  function receive(m: any): void {
    switch (m.t) {
      case 'ready':
        handler({ t: 'boot', version: '2.0.0', standalone: true, params: list, presets, patch: patch(), settings: { theme: new URLSearchParams(location.search).get('theme') ?? '', keys: true } });
        requestAnimationFrame(tick);
        break;
      case 'set': values[m.i] = m.v; break;
      case 'end':
      case 'commit':
        commit();
        handler({ t: 'edited', edited: history.length > 0 });
        break;
      case 'routes': routes = m.list; break;
      case 'shape': shapes[m.i] = m.points; break;
      case 'macro': macros[m.i] = m.name; commit(); break;
      case 'undo': restore(history, future); break;
      case 'redo': restore(future, history); break;
      case 'note':
        if (m.on) {
          held.set(m.n, seconds());
          last = m.n;
          meter[sourceIndex.get('velocity')!] = m.v;
          meter[sourceIndex.get('random')!] = Math.random() * 2 - 1;
        } else {
          held.delete(m.n);
          if (!held.size) released = seconds();
        }
        break;
      case 'expr':
        meter[sourceIndex.get('bend')!] = Math.max(-1, Math.min(1, m.bend / 12));
        meter[sourceIndex.get('pressure')!] = m.press;
        meter[sourceIndex.get('slide')!] = m.slide;
        break;
      case 'wheel': meter[sourceIndex.get('wheel')!] = m.v; break;
      case 'panic': held.clear(); released = seconds(); break;
      case 'load':
      case 'step': {
        const i = m.t === 'load' ? presets.findIndex((p) => p.id === m.id) : presets.indexOf(preset) + m.by;
        preset = presets[(i + presets.length) % presets.length];
        handler({ t: 'patch', ...patch() });
        break;
      }
      case 'call': {
        let result: unknown = true;
        if (m.name === 'savePreset') {
          preset = { id: `user/${m.arg.name}`, name: m.arg.name, category: m.arg.category, factory: false };
          presets = [...presets, preset];
          handler({ t: 'presets', list: presets });
          handler({ t: 'patch', ...patch() });
          result = preset.id;
        }
        if (m.name === 'deletePreset') {
          presets = presets.filter((p) => p.id !== m.arg);
          handler({ t: 'presets', list: presets });
        }
        if (m.name === 'refreshPresets') result = presets;
        handler({ t: 'reply', id: m.id, result });
        break;
      }
    }
  }
  return {
    send: (m: Message) => queueMicrotask(() => receive(structuredClone(m))),
    receive: (h) => (handler = h),
  };
}
