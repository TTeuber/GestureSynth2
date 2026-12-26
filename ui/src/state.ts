import { clamp, fromNorm, type ParamInfo, type Point, type Route, sources, toNorm } from './maths';

// The page's copy of the patch, and the only place that changes it. Controls call the
// functions here; they update this copy, tell whoever is listening, and pass the
// change to the synth.

export interface Preset {
  id: string;
  name: string;
  category: string;
  factory: boolean;
}

export interface Meters {
  mod: Float32Array; // modulated 0..1 value of every parameter that can be modulated
  sources: Float32Array;
  lfoPhase: number[];
  envStage: number[];
  envProgress: number[];
  notes: number[]; // one bit per sounding note
  peak: [number, number];
  arpStep: number;
  voices: number;
  hostTempo: boolean;
}

export type Message = { t: string; [key: string]: unknown };
export interface Backend {
  send(message: Message): void;
  receive(handler: (message: any) => void): void;
}

type Topic = 'params' | 'routes' | 'shapes' | 'macros' | 'preset' | 'presets' | 'meters' | 'armed' | 'selected' | 'page';

export const state = {
  params: [] as ParamInfo[],
  index: new Map<string, number>(),
  values: new Float32Array(0),
  routes: [] as Route[],
  shapes: [] as Point[][],
  macros: ['', '', '', ''],
  presets: [] as Preset[],
  preset: { id: '', name: '', category: '', edited: false, undo: false, redo: false },
  standalone: false,
  version: '',
  /** The source whose routes are being shown and edited, if any. */
  armed: null as string | null,
  /** The source shown on the mod page. */
  selected: 'lfo1',
  page: 'synth',
  meters: {
    mod: new Float32Array(0),
    sources: new Float32Array(sources.length),
    lfoPhase: [0, 0, 0, 0],
    envStage: [0, 0, 0, 0],
    envProgress: [0, 0, 0, 0],
    notes: [0, 0, 0, 0],
    peak: [0, 0],
    arpStep: -1,
    voices: 0,
    hostTempo: false,
  } as Meters,
};

export const kMaxRoutes = 18;

let backend: Backend;
let modIndices: number[] = [];
const topicListeners = new Map<Topic, Set<() => void>>();
const paramListeners = new Map<number, Set<() => void>>();
const replies = new Map<number, (result: any) => void>();
let nextCall = 1;

export function on(topic: Topic, fn: () => void): void {
  if (!topicListeners.has(topic)) topicListeners.set(topic, new Set());
  topicListeners.get(topic)!.add(fn);
}
const emit = (topic: Topic) => topicListeners.get(topic)?.forEach((fn) => fn());

export function onParam(ids: string | string[], fn: () => void): void {
  for (const id of typeof ids === 'string' ? [ids] : ids) {
    const i = indexOf(id);
    if (!paramListeners.has(i)) paramListeners.set(i, new Set());
    paramListeners.get(i)!.add(fn);
  }
}
const emitParam = (i: number) => paramListeners.get(i)?.forEach((fn) => fn());

export function indexOf(id: string): number {
  const i = state.index.get(id);
  if (i === undefined) throw new Error(`No parameter called ${id}`);
  return i;
}
export const info = (id: string) => state.params[indexOf(id)];
export const norm = (id: string) => state.values[indexOf(id)];
export const value = (id: string) => fromNorm(info(id), norm(id));
/** The 0..1 value including modulation, as of the last block of audio. */
export const live = (id: string) => (state.routes.some((r) => r.to === id && !r.bypassed) ? state.meters.mod[indexOf(id)] : norm(id));
export const isOn = (id: string) => norm(id) >= 0.5;

//------------------------------------------------------------------------------
// Changing things

export function begin(id: string): void {
  backend.send({ t: 'begin', i: indexOf(id) });
}
export function set(id: string, n: number): void {
  const i = indexOf(id);
  const p = state.params[i];
  n = clamp(n);
  if (p.kind === 'integer' || p.kind === 'choice' || p.kind === 'toggle') n = toNorm(p, fromNorm(p, n));
  if (state.values[i] === Math.fround(n)) return;
  state.values[i] = n;
  backend.send({ t: 'set', i, v: n });
  emitParam(i);
  emit('params');
}
export function end(id: string): void {
  backend.send({ t: 'end', i: indexOf(id) });
}
/** One complete change, as a single undo step. */
export function change(id: string, n: number): void {
  begin(id);
  set(id, n);
  end(id);
}
export const changeTo = (id: string, v: number) => change(id, toNorm(info(id), v));
export const reset = (id: string) => changeTo(id, info(id).def);

export const commit = () => backend.send({ t: 'commit' });

export function setRoutes(routes: Route[]): void {
  state.routes = routes.slice(0, kMaxRoutes);
  backend.send({ t: 'routes', list: state.routes });
  emit('routes');
}

export const findRoute = (from: string, to: string) => state.routes.find((r) => r.from === from && r.to === to);

/** Creates, changes or (with null) removes the route between a source and a control. */
export function setDepth(from: string, to: string, depth: number | null): boolean {
  const existing = findRoute(from, to);
  if (depth === null) {
    setRoutes(state.routes.filter((r) => r !== existing));
    return true;
  }
  if (existing) {
    setRoutes(state.routes.map((r) => (r === existing ? { ...r, depth: clamp(depth, -1, 1) } : r)));
    return true;
  }
  if (state.routes.length >= kMaxRoutes || !info(to).mod) return false;
  const natural = sources.find((s) => s.id === from)!.bipolar;
  setRoutes([...state.routes, { from, to, depth: clamp(depth, -1, 1), bipolar: natural }]);
  return true;
}

export function editRoute(route: Route, edit: Partial<Route>): void {
  setRoutes(state.routes.map((r) => (r === route ? { ...r, ...edit } : r)));
}

export function setShape(lfo: number, points: Point[]): void {
  state.shapes[lfo] = points;
  backend.send({ t: 'shape', i: lfo, points });
  emit('shapes');
}

/** What a source is called on screen: macros can be given names. */
export function sourceName(id: string): string {
  const s = sources.find((x) => x.id === id)!;
  return (id.startsWith('macro') && state.macros[Number(id.slice(-1)) - 1]) || s.label;
}

export function setMacroName(i: number, name: string): void {
  state.macros[i] = name;
  backend.send({ t: 'macro', i, name });
  emit('macros');
}

export function arm(source: string | null): void {
  if (source) select(source);
  if (state.armed === source) return;
  state.armed = source;
  emit('armed');
}
export function select(source: string): void {
  if (state.selected === source) return;
  state.selected = source;
  emit('selected');
}
export function showPage(page: string): void {
  state.page = page;
  emit('page');
}

export const send = (message: Message) => backend.send(message);
export function call<T>(name: string, arg: unknown = null): Promise<T> {
  const id = nextCall++;
  return new Promise((resolve) => {
    replies.set(id, resolve);
    backend.send({ t: 'call', id, name, arg });
  });
}

//------------------------------------------------------------------------------
// Hearing back from the synth

function takePatch(patch: any): void {
  state.values = Float32Array.from(patch.values);
  state.routes = patch.routes;
  state.shapes = patch.shapes;
  state.macros = patch.macros;
  state.preset = { id: patch.id, name: patch.name, category: patch.category, edited: patch.edited, undo: patch.undo, redo: patch.redo };
}

/** Resolves once the synth has said what it is; settings come back with it. */
export function connect(to: Backend): Promise<{ theme: string; keys: boolean }> {
  backend = to;
  return new Promise((resolve) => {
    to.receive((m) => {
      switch (m.t) {
        case 'boot':
          state.params = m.params;
          state.index = new Map(state.params.map((p, i) => [p.id, i]));
          modIndices = state.params.flatMap((p, i) => (p.mod ? [i] : []));
          state.meters.mod = new Float32Array(state.params.length);
          state.presets = m.presets;
          state.standalone = m.standalone;
          state.version = m.version;
          takePatch(m.patch);
          resolve(m.settings);
          break;

        case 'patch':
          takePatch(m);
          paramListeners.forEach((_, i) => emitParam(i));
          emit('params');
          emit('routes');
          emit('shapes');
          emit('macros');
          emit('preset');
          break;

        case 'params':
          for (let k = 0; k < m.c.length; k += 2) {
            state.values[m.c[k]] = m.c[k + 1];
            emitParam(m.c[k]);
          }
          emit('params');
          break;

        case 'edited':
          state.preset.edited = m.edited;
          emit('preset');
          break;

        case 'meters': {
          const meters = state.meters;
          modIndices.forEach((i, k) => (meters.mod[i] = m.m[k]));
          meters.sources.set(m.s);
          meters.lfoPhase = m.lfo;
          meters.envStage = m.stage;
          meters.envProgress = m.prog;
          meters.notes = m.notes;
          meters.peak = m.peak;
          meters.arpStep = m.arp;
          meters.voices = m.voices;
          meters.hostTempo = m.host;
          emit('meters');
          break;
        }

        case 'presets':
          state.presets = m.list;
          emit('presets');
          break;

        case 'reply':
          replies.get(m.id)?.(m.result);
          replies.delete(m.id);
          break;
      }
    });
    to.send({ t: 'ready' });
  });
}
