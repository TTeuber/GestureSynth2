// Client-side model of the synth: parameter values, modulation routings, LFO
// shapes and the latest telemetry frame. All edits are applied locally first
// (so the UI is instant) and forwarded to the plugin.

import type { Backend } from "../bridge/backend";
import { decodeFrame, type Frame } from "./frame";
import { clamp, defaultNorm, snapNorm, toNorm, toPlain } from "./params";
import type { FrameLayout, LfoPoint, MidiMapPayload, ParamSpec, PresetInfo, PresetsPayload, Routing, SourceSpec } from "./types";

export class Store {
  ready = false;
  product = "Gesture Synth 2";
  version = "";
  specs: ParamSpec[] = [];
  sources: SourceSpec[] = [];
  values = new Float32Array(0);
  mods: Routing[] = [];
  lfos: LfoPoint[][] = [];
  frame: Frame | null = null;
  presets: PresetInfo[] = [];
  currentPreset = { id: "", name: "init" };
  /** The patch was edited here since the preset was loaded or saved */
  presetModified = false;
  /** Parameter waiting for a MIDI controller to be moved, if any */
  midiLearning: string | null = null;
  /** Controller number -> parameter key */
  midiMap: Record<string, string> = {};

  private bySpecKey = new Map<string, ParamSpec>();
  private bySourceKey = new Map<string, number>();
  private layout: FrameLayout | null = null;
  private gestures = new Set<string>();
  private modGestureActive = false;
  private lfoGestureActive = false;
  private listeners = new Set<() => void>();
  private frameListeners = new Set<() => void>();

  constructor(readonly backend: Backend) {
    backend.on("init", (init) => {
      this.product = init.product;
      this.version = init.version;
      this.specs = init.params;
      this.sources = init.sources;
      this.layout = init.frameLayout;
      this.bySpecKey = new Map(this.specs.map((s) => [s.key, s]));
      this.bySourceKey = new Map(this.sources.map((s, i) => [s.key, i]));
      this.values = new Float32Array(this.specs.length);
      for (const s of this.specs) this.values[s.index] = init.values[s.key] ?? defaultNorm(s);
      this.mods = init.mods;
      this.lfos = init.lfos;
      if (init.presets) this.applyPresets(init.presets);
      if (init.midiMap) this.applyMidiMap(init.midiMap);
      this.ready = true;
      this.notify();
    });
    backend.on("values", (values) => {
      for (const [key, v] of Object.entries(values)) {
        const s = this.bySpecKey.get(key);
        if (s && !this.gestures.has(key)) this.values[s.index] = v;
      }
      this.notify();
    });
    backend.on("mods", (mods) => {
      if (this.modGestureActive) return;
      this.mods = mods;
      this.notify();
    });
    backend.on("lfos", (lfos) => {
      if (this.lfoGestureActive) return;
      this.lfos = lfos;
      this.notify();
    });
    backend.on("presets", (p) => {
      this.applyPresets(p);
      this.notify();
    });
    backend.on("midiMap", (m) => {
      this.applyMidiMap(m);
      this.notify();
    });
    backend.on("frame", (b64) => {
      if (!this.layout) return;
      const frame = decodeFrame(b64, this.layout);
      if (frame) {
        this.frame = frame;
        for (const l of this.frameListeners) l();
      }
    });
  }

  connect(): void {
    this.backend.send({ t: "hello" });
  }

  onChange(fn: () => void): () => void {
    this.listeners.add(fn);
    return () => this.listeners.delete(fn);
  }

  onFrame(fn: () => void): () => void {
    this.frameListeners.add(fn);
    return () => this.frameListeners.delete(fn);
  }

  private notify(): void {
    for (const l of this.listeners) l();
  }

  // --- Parameters ----------------------------------------------------------

  spec(key: string): ParamSpec {
    const s = this.bySpecKey.get(key);
    if (!s) throw new Error(`unknown parameter ${key}`);
    return s;
  }

  hasParam(key: string): boolean {
    return this.bySpecKey.has(key);
  }

  norm(key: string): number {
    return this.values[this.spec(key).index] ?? 0;
  }

  plain(key: string): number {
    const s = this.spec(key);
    return toPlain(s, this.values[s.index]);
  }

  /** Modulated value as reported by the engine (falls back to the base value) */
  live(key: string): number {
    const s = this.spec(key);
    if (this.frame && s.mod !== "none") return this.frame.live(s.index);
    return this.values[s.index];
  }

  livePlain(key: string): number {
    return toPlain(this.spec(key), this.live(key));
  }

  isGesturing(key: string): boolean {
    return this.gestures.has(key);
  }

  beginGesture(key: string): void {
    if (this.gestures.has(key)) return;
    this.gestures.add(key);
    this.backend.send({ t: "begin", key });
  }

  endGesture(key: string): void {
    if (!this.gestures.delete(key)) return;
    this.backend.send({ t: "end", key });
  }

  /** Set a normalised value. Wraps itself in a gesture if none is active. */
  setNorm(key: string, norm: number): void {
    const s = this.spec(key);
    const v = snapNorm(s, clamp(norm, 0, 1));
    const standalone = !this.gestures.has(key);
    if (standalone) this.beginGesture(key);
    if (v !== this.values[s.index]) {
      this.values[s.index] = v;
      this.edited();
      this.backend.send({ t: "set", key, v });
      this.notify();
    }
    if (standalone) this.endGesture(key);
  }

  setPlainValue(key: string, plain: number): void {
    this.setNorm(key, toNorm(this.spec(key), plain));
  }

  resetToDefault(key: string): void {
    this.setNorm(key, defaultNorm(this.spec(key)));
  }

  // --- Modulation -----------------------------------------------------------

  sourceIndex(key: string): number {
    return this.bySourceKey.get(key) ?? -1;
  }

  sourceSpec(key: string): SourceSpec | undefined {
    const i = this.bySourceKey.get(key);
    return i === undefined ? undefined : this.sources[i];
  }

  /** Current value of a source (newest voice for per-voice sources) */
  sourceValue(key: string): number {
    const i = this.sourceIndex(key);
    return this.frame && i >= 0 ? this.frame.source(i) : 0;
  }

  routing(src: string, dst: string): Routing | undefined {
    return this.mods.find((r) => r.src === src && r.dst === dst);
  }

  routingsTo(dst: string): Routing[] {
    return this.mods.filter((r) => r.dst === dst);
  }

  routingsFrom(src: string): Routing[] {
    return this.mods.filter((r) => r.src === src);
  }

  canModulate(dst: string): boolean {
    return this.bySpecKey.get(dst)?.mod !== "none" && this.bySpecKey.has(dst);
  }

  beginModGesture(): void {
    this.modGestureActive = true;
    this.backend.send({ t: "mod", op: "begin" });
  }

  endModGesture(): void {
    this.modGestureActive = false;
  }

  setModDepth(src: string, dst: string, depth: number): void {
    if (!this.canModulate(dst)) return;
    depth = clamp(depth, -1, 1);
    const r = this.routing(src, dst);
    if (r) r.depth = depth;
    else {
      if (this.mods.length >= 64) return;
      this.mods = [...this.mods, { src, dst, depth, bipolar: this.sourceSpec(src)?.bipolar ?? false, bypass: false }];
    }
    this.edited();
    this.backend.send({ t: "mod", op: "depth", src, dst, depth });
    this.notify();
  }

  removeMod(src: string, dst: string): void {
    this.mods = this.mods.filter((r) => !(r.src === src && r.dst === dst));
    this.edited();
    this.backend.send({ t: "mod", op: "remove", src, dst });
    this.notify();
  }

  setModFlag(src: string, dst: string, op: "bipolar" | "bypass", value: boolean): void {
    const r = this.routing(src, dst);
    if (!r) return;
    if (op === "bipolar") r.bipolar = value;
    else r.bypass = value;
    this.edited();
    this.backend.send({ t: "mod", op, src, dst, value });
    this.notify();
  }

  // --- LFO shapes -------------------------------------------------------------

  beginLfoGesture(): void {
    this.lfoGestureActive = true;
  }

  endLfoGesture(): void {
    this.lfoGestureActive = false;
  }

  setLfoShape(lfo: number, points: LfoPoint[], newTransaction: boolean): void {
    this.lfos = this.lfos.map((p, i) => (i === lfo ? points : p));
    this.edited();
    this.backend.send({ t: "lfoShape", lfo, points, newTransaction });
    this.notify();
  }

  // --- Presets ----------------------------------------------------------------

  private applyPresets(p: PresetsPayload): void {
    this.presets = p.list;
    if (p.current.id !== this.currentPreset.id || p.current.name !== this.currentPreset.name) this.presetModified = false;
    this.currentPreset = p.current;
  }

  private edited(): void {
    this.presetModified = true;
  }

  loadPreset(id: string): void {
    this.presetModified = false;
    this.backend.send({ t: "loadPreset", id });
  }

  initPreset(): void {
    this.presetModified = false;
    this.backend.send({ t: "initPreset" });
  }

  savePreset(name: string): void {
    if (!name.trim()) return;
    this.presetModified = false;
    this.backend.send({ t: "savePreset", name: name.trim() });
  }

  deletePreset(id: string): void {
    this.backend.send({ t: "deletePreset", id });
  }

  revealPresets(): void {
    this.backend.send({ t: "revealPresets" });
  }

  /** Load the next (+1) or previous (-1) preset in the list */
  stepPreset(dir: 1 | -1): void {
    const n = this.presets.length;
    if (!n) return;
    const i = this.presets.findIndex((p) => p.id === this.currentPreset.id);
    const next = i < 0 ? (dir > 0 ? 0 : n - 1) : (i + dir + n) % n;
    this.loadPreset(this.presets[next].id);
  }

  // --- MIDI learn ---------------------------------------------------------------

  private applyMidiMap(m: MidiMapPayload): void {
    this.midiLearning = m.learning;
    this.midiMap = m.map;
  }

  /** Controller mapped to a parameter, or null */
  ccFor(key: string): number | null {
    const cc = Object.keys(this.midiMap).find((c) => this.midiMap[c] === key);
    return cc === undefined ? null : Number(cc);
  }

  midiLearn(key: string): void {
    this.midiLearning = key;
    this.backend.send({ t: "midiLearn", key });
    this.notify();
  }

  midiLearnCancel(): void {
    this.midiLearning = null;
    this.backend.send({ t: "midiLearnCancel" });
    this.notify();
  }

  midiForget(key: string): void {
    for (const cc of Object.keys(this.midiMap)) if (this.midiMap[cc] === key) delete this.midiMap[cc];
    this.backend.send({ t: "midiForget", key });
    this.notify();
  }

  // --- Misc -------------------------------------------------------------------

  sendMidi(bytes: number[]): void {
    this.backend.send({ t: "midi", bytes });
  }

  undo(): void {
    this.backend.send({ t: "undo" });
  }

  redo(): void {
    this.backend.send({ t: "redo" });
  }
}
