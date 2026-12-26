// A small simulation of the engine, used when the UI runs in a normal browser
// (`npm run dev`). It speaks the same protocol as the plugin so the whole UI
// can be developed and tested without building C++. Add `?demo` to the URL to
// have it play a looping chord.

import specJson from "../mock/spec.json";
import { bendCurve, clamp, defaultNorm, snapNorm, toNorm, toPlain } from "../model/params";
import type { BackendEvents, FrameLayout, LfoPoint, ParamSpec, PresetFile, PresetInfo, Routing, SourceSpec, UiMessage } from "../model/types";
import type { Backend, EventName } from "./backend";

const specs = specJson as ParamSpec[];

// The plugin's factory presets, read straight from the repo
const factoryFiles = import.meta.glob("../../../assets/presets/*/*.gs2preset", { query: "?raw", import: "default", eager: true }) as Record<string, string>;
const categoryOrder = ["templates", "pads", "keys", "bass", "leads", "plucks", "arps", "fx", "user"];
const factoryPresets: PresetFile[] = Object.values(factoryFiles)
  .map((text) => JSON.parse(text) as PresetFile)
  .sort((a, b) => categoryOrder.indexOf(a.category) - categoryOrder.indexOf(b.category) || a.name.localeCompare(b.name));
const kUserPresetsKey = "gs2.mockUserPresets";
const sources: SourceSpec[] = [
  ["env1", "env 1", false, true],
  ["env2", "env 2", false, true],
  ["env3", "env 3", false, true],
  ["env4", "env 4", false, true],
  ["lfo1", "lfo 1", true, true],
  ["lfo2", "lfo 2", true, true],
  ["lfo3", "lfo 3", true, true],
  ["lfo4", "lfo 4", true, true],
  ["velocity", "vel", false, true],
  ["key", "key", true, true],
  ["random", "rand", true, true],
  ["pressure", "press", false, true],
  ["slide", "slide", false, true],
  ["modwheel", "mw", false, false],
  ["pitchbend", "pb", true, false],
  ["expression", "exp", false, false],
  ["macro1", "m1", false, false],
  ["macro2", "m2", false, false],
  ["macro3", "m3", false, false],
  ["macro4", "m4", false, false],
].map(([key, label, bipolar, perVoice]) => ({ key, label, bipolar, perVoice }) as SourceSpec);

const numVoices = 16;
const voiceStride = 5 + 4 * 3 + 4;
const layout: FrameLayout = (() => {
  const live = 8;
  const source = live + specs.length;
  const lfoPhase = source + sources.length;
  const voices = lfoPhase + 4;
  const scope = voices + numVoices * voiceStride;
  return { size: scope + 1024, live, source, lfoPhase, voices, voiceStride, numVoices, scope, scopeSize: 1024 };
})();

const defaultShapes: LfoPoint[][] = [
  [
    [0, 0, 0.45],
    [0.25, 1, -0.45],
    [0.5, 0, 0.45],
    [0.75, -1, -0.45],
    [1, 0, 0],
  ],
  [
    [0, 0, 0],
    [0.25, 1, 0],
    [0.75, -1, 0],
    [1, 0, 0],
  ],
  [
    [0, 1, 0],
    [0.5, 1, 0],
    [0.5, -1, 0],
    [1, -1, 0],
  ],
  [
    [0, 1, 0],
    [1, -1, 0],
  ],
];

function evalShape(points: LfoPoint[], x: number): number {
  if (x <= points[0][0]) return points[0][1];
  for (let i = 0; i + 1 < points.length; i++) {
    const [ax, ay, ac] = points[i];
    const [bx, by] = points[i + 1];
    if (x >= ax && x < bx) return ay + (by - ay) * bendCurve((x - ax) / (bx - ax), ac);
  }
  return points[points.length - 1][1];
}

interface MockVoice {
  note: number;
  velocity: number;
  held: boolean;
  started: number;
  env: { stage: number; t: number; value: number; releaseFrom: number }[];
  lfoPhase: number[];
  random: number;
}

export class MockBackend implements Backend {
  readonly isMock = true;
  private handlers = new Map<string, ((payload: unknown) => void)[]>();
  private values = new Float32Array(specs.map((s) => defaultNorm(s)));
  private mods: Routing[] = [];
  private lfos: LfoPoint[][] = defaultShapes.map((s) => s.map((p) => [...p] as LfoPoint));
  private voices: MockVoice[] = [];
  private globalLfoPhase = [0, 0, 0, 0];
  private modWheel = 0;
  private pitchBend = 0;
  private time = 0;
  private counter = 0;
  private scopePhase = 0;

  constructor() {
    this.mods = [
      { src: "env2", dst: "cutoff", depth: 0.35, bipolar: false, bypass: false },
      { src: "lfo1", dst: "oscPw", depth: 0.4, bipolar: true, bypass: false },
    ];
    setInterval(() => this.tick(1 / 60), 1000 / 60);
    if (new URLSearchParams(location.search).has("demo")) this.startDemo();
  }

  send(m: UiMessage): void {
    switch (m.t) {
      case "hello":
        setTimeout(() => this.emit("init", this.initPayload()), 10);
        break;
      case "set": {
        const s = specs.find((p) => p.key === m.key);
        if (s) {
          this.values[s.index] = m.v;
          this.emit("values", { [m.key]: m.v });
        }
        break;
      }
      case "mod":
        this.handleMod(m);
        break;
      case "lfoShape":
        this.lfos[m.lfo] = m.points;
        this.emit("lfos", this.lfos);
        break;
      case "midi":
        this.handleMidi(m.bytes);
        break;
      case "midiLearn":
        this.learning = m.key;
        this.emitMidiMap();
        break;
      case "midiLearnCancel":
        this.learning = null;
        this.emitMidiMap();
        break;
      case "midiForget":
        for (const cc of Object.keys(this.midiMap)) if (this.midiMap[cc] === m.key) delete this.midiMap[cc];
        this.emitMidiMap();
        break;
      case "loadPreset": {
        const preset = m.id.startsWith("factory/") ? factoryPresets.find((p) => `factory/${p.name}` === m.id) : this.userPresets()[m.id.slice(5)];
        if (preset) {
          this.applyPreset(preset);
          this.current = { id: m.id, name: preset.name };
          this.emitPresets();
        }
        break;
      }
      case "initPreset":
        this.applyPreset({ name: "init", category: "templates" });
        this.current = { id: "", name: "init" };
        this.emitPresets();
        break;
      case "savePreset": {
        const user = this.userPresets();
        user[m.name] = this.capturePreset(m.name);
        this.storeUserPresets(user);
        this.current = { id: `user/${m.name}`, name: m.name };
        this.emitPresets();
        break;
      }
      case "deletePreset": {
        const user = this.userPresets();
        delete user[m.id.slice(5)];
        this.storeUserPresets(user);
        this.emitPresets();
        break;
      }
      default:
        break;
    }
  }

  on<E extends EventName>(event: E, handler: (payload: BackendEvents[E]) => void): void {
    const list = this.handlers.get(event) ?? [];
    list.push(handler as (p: unknown) => void);
    this.handlers.set(event, list);
  }

  private emit<E extends EventName>(event: E, payload: BackendEvents[E]): void {
    for (const h of this.handlers.get(event) ?? []) h(payload);
  }

  // --- Presets (user presets live in localStorage) ---------------------------------------

  private current = { id: "", name: "init" };

  // --- MIDI learn (the on-screen mod wheel stands in for a hardware controller) ---------

  private learning: string | null = null;
  private midiMap: Record<string, string> = {};

  private emitMidiMap(): void {
    this.emit("midiMap", { learning: this.learning, map: { ...this.midiMap } });
  }

  private learnController(cc: number, value: number): void {
    if (cc >= 120) return;
    if (this.learning) {
      for (const c of Object.keys(this.midiMap)) if (this.midiMap[c] === this.learning) delete this.midiMap[c];
      this.midiMap[String(cc)] = this.learning;
      this.learning = null;
      this.emitMidiMap();
    }
    const key = this.midiMap[String(cc)];
    const s = key ? specs.find((p) => p.key === key) : undefined;
    if (s) {
      this.values[s.index] = snapNorm(s, value / 127);
      this.emit("values", { [s.key]: this.values[s.index] });
    }
  }

  private userPresets(): Record<string, PresetFile> {
    try {
      return JSON.parse(localStorage.getItem(kUserPresetsKey) ?? "{}") as Record<string, PresetFile>;
    } catch {
      return {};
    }
  }

  private storeUserPresets(user: Record<string, PresetFile>): void {
    try {
      localStorage.setItem(kUserPresetsKey, JSON.stringify(user));
    } catch {
      // storage may be unavailable
    }
  }

  private presetList(): PresetInfo[] {
    const factory = factoryPresets.map((p) => ({ id: `factory/${p.name}`, name: p.name, category: p.category, factory: true }));
    const user = Object.keys(this.userPresets())
      .sort((a, b) => a.localeCompare(b))
      .map((name) => ({ id: `user/${name}`, name, category: "user", factory: false }));
    return [...factory, ...user];
  }

  private emitPresets(): void {
    this.emit("presets", { list: this.presetList(), current: { ...this.current } });
  }

  private applyPreset(p: PresetFile): void {
    const changed: Record<string, number> = {};
    for (const s of specs) {
      const plain = p.params?.[s.key] ?? s.def;
      const v = snapNorm(s, clamp(toNorm(s, plain), 0, 1));
      this.values[s.index] = v;
      changed[s.key] = v;
    }
    this.mods = (p.mods ?? [])
      .filter((r) => sources.some((s) => s.key === r.src) && specs.some((s) => s.key === r.dst && s.mod !== "none"))
      .map((r) => ({ src: r.src, dst: r.dst, depth: r.depth, bipolar: r.bipolar ?? sources.find((s) => s.key === r.src)!.bipolar, bypass: r.bypass ?? false }));
    this.lfos = defaultShapes.map((d, i) => (p.lfos?.[i]?.length ? p.lfos[i] : d).map((pt) => [...pt] as LfoPoint));
    this.emit("values", changed);
    this.emit("mods", this.mods.map((r) => ({ ...r })));
    this.emit("lfos", this.lfos);
  }

  private capturePreset(name: string): PresetFile {
    const params: Record<string, number> = {};
    for (const s of specs) params[s.key] = toPlain(s, this.values[s.index]);
    return { format: "gesture-synth-2-preset", version: 1, name, category: "user", params, mods: this.mods.map((r) => ({ ...r })), lfos: this.lfos };
  }

  private initPayload(): BackendEvents["init"] {
    const values: Record<string, number> = {};
    specs.forEach((s) => (values[s.key] = this.values[s.index]));
    return {
      product: "Gesture Synth 2",
      version: "mock",
      params: specs,
      sources,
      frameLayout: layout,
      values,
      mods: this.mods,
      lfos: this.lfos,
      presets: { list: this.presetList(), current: { ...this.current } },
      midiMap: { learning: this.learning, map: { ...this.midiMap } },
    };
  }

  private handleMod(m: Extract<UiMessage, { t: "mod" }>): void {
    if (m.op === "begin") return;
    if (m.op === "clear") this.mods = [];
    else if (m.op === "depth") {
      const r = this.mods.find((x) => x.src === m.src && x.dst === m.dst);
      if (r) r.depth = m.depth;
      else {
        const src = sources.find((s) => s.key === m.src);
        this.mods.push({ src: m.src, dst: m.dst, depth: m.depth, bipolar: src?.bipolar ?? false, bypass: false });
      }
    } else if (m.op === "remove") this.mods = this.mods.filter((x) => !(x.src === m.src && x.dst === m.dst));
    else if (m.op === "bipolar" || m.op === "bypass") {
      const r = this.mods.find((x) => x.src === m.src && x.dst === m.dst);
      if (r && m.op === "bipolar") r.bipolar = m.value;
      if (r && m.op === "bypass") r.bypass = m.value;
    }
    this.emit("mods", this.mods.map((r) => ({ ...r })));
  }

  private handleMidi(bytes: number[]): void {
    const status = bytes[0] & 0xf0;
    if (status === 0x90 && bytes[2] > 0) this.noteOn(bytes[1], bytes[2] / 127);
    else if (status === 0x80 || (status === 0x90 && bytes[2] === 0)) this.noteOff(bytes[1]);
    else if (status === 0xb0) {
      if (bytes[1] === 1) this.modWheel = bytes[2] / 127;
      this.learnController(bytes[1], bytes[2]);
    }
    else if (status === 0xe0) this.pitchBend = ((bytes[2] << 7) + bytes[1] - 8192) / 8192;
  }

  private noteOn(note: number, velocity: number): void {
    this.voices = this.voices.filter((v) => v.note !== note);
    if (this.voices.length >= numVoices) this.voices.shift();
    this.voices.push({
      note,
      velocity,
      held: true,
      started: this.time,
      env: [0, 1, 2, 3].map(() => ({ stage: 1, t: 0, value: 0, releaseFrom: 0 })),
      lfoPhase: [0, 0, 0, 0],
      random: Math.random() * 2 - 1,
    });
  }

  private noteOff(note: number): void {
    for (const v of this.voices)
      if (v.note === note && v.held) {
        v.held = false;
        for (const e of v.env) {
          e.releaseFrom = e.value;
          e.stage = 4;
          e.t = 0;
        }
      }
  }

  private startDemo(): void {
    const chords = [
      [48, 60, 63, 67],
      [44, 56, 60, 63],
      [46, 58, 62, 65],
      [43, 55, 59, 62],
    ];
    let i = 0;
    const play = () => {
      const chord = chords[i++ % chords.length];
      chord.forEach((n) => this.noteOn(n, 0.8));
      setTimeout(() => chord.forEach((n) => this.noteOff(n)), 1600);
    };
    play();
    setInterval(play, 2000);
  }

  private plain(key: string): number {
    const s = specs.find((p) => p.key === key)!;
    return toPlain(s, this.values[s.index]);
  }

  private tick(dt: number): void {
    this.time += dt;
    const lfoRates = [0, 1, 2, 3].map((l) => this.plain(`lfo${l + 1}Rate`));
    for (let l = 0; l < 4; l++) this.globalLfoPhase[l] = (this.globalLfoPhase[l] + lfoRates[l] * dt) % 1;

    for (const v of this.voices) {
      v.env.forEach((e, i) => {
        const a = this.plain(`env${i + 1}Attack`);
        const d = this.plain(`env${i + 1}Decay`);
        const s = this.plain(`env${i + 1}Sustain`);
        const r = this.plain(`env${i + 1}Release`);
        if (e.stage === 1) {
          e.t += dt / a;
          e.value = bendCurve(Math.min(1, e.t), 0.35);
          if (e.t >= 1) {
            e.stage = 2;
            e.t = 0;
          }
        } else if (e.stage === 2) {
          e.t += dt / d;
          e.value = s + (1 - s) * (1 - bendCurve(Math.min(1, e.t), 0.6));
          if (e.t >= 1) {
            e.stage = 3;
            e.t = 0;
          }
        } else if (e.stage === 3) e.value = s;
        else if (e.stage === 4) {
          e.t += dt / r;
          e.value = e.releaseFrom * (1 - bendCurve(Math.min(1, e.t), 0.6));
          if (e.t >= 1) {
            e.stage = 0;
            e.value = 0;
          }
        }
      });
      for (let l = 0; l < 4; l++) v.lfoPhase[l] = (v.lfoPhase[l] + lfoRates[l] * dt) % 1;
    }
    this.voices = this.voices.filter((v) => v.env[0].stage !== 0);
    this.emitFrame();
  }

  private emitFrame(): void {
    const f = new Float32Array(layout.size);
    const newest = this.voices.length - 1;
    const nv = this.voices[newest];
    const srcValues = new Float32Array(sources.length);
    if (nv) {
      for (let e = 0; e < 4; e++) srcValues[e] = nv.env[e].value;
      for (let l = 0; l < 4; l++) srcValues[4 + l] = evalShape(this.lfos[l], nv.lfoPhase[l]);
      srcValues[8] = nv.velocity;
      srcValues[9] = Math.max(-1, Math.min(1, (nv.note - 60) / 48));
      srcValues[10] = nv.random;
    } else {
      for (let l = 0; l < 4; l++) srcValues[4 + l] = evalShape(this.lfos[l], this.globalLfoPhase[l]);
    }
    srcValues[13] = this.modWheel;
    srcValues[14] = this.pitchBend;
    for (let m = 0; m < 4; m++) srcValues[16 + m] = this.values[specs.find((s) => s.key === `macro${m + 1}`)!.index];

    f[0] = ++this.counter;
    f[1] = this.voices.length;
    f[2] = newest;
    f[6] = 120;
    f[7] = -1;
    for (let p = 0; p < specs.length; p++) f[layout.live + p] = this.values[p];
    for (const r of this.mods) {
      if (r.bypass) continue;
      const si = sources.findIndex((s) => s.key === r.src);
      const di = specs.findIndex((s) => s.key === r.dst);
      if (si < 0 || di < 0) continue;
      let v = srcValues[si];
      if (sources[si].bipolar !== r.bipolar) v = r.bipolar ? v * 2 - 1 : (v + 1) / 2;
      f[layout.live + di] = Math.max(0, Math.min(1, f[layout.live + di] + r.depth * v));
    }
    f.set(srcValues, layout.source);
    for (let l = 0; l < 4; l++) f[layout.lfoPhase + l] = nv ? nv.lfoPhase[l] : this.globalLfoPhase[l];

    this.voices.forEach((v, i) => {
      const o = layout.voices + i * layout.voiceStride;
      f[o] = v.note;
      f[o + 1] = 1;
      f[o + 2] = v.held ? 1 : 0;
      f[o + 3] = v.env[0].value;
      f[o + 4] = 440 * Math.pow(2, (v.note - 69) / 12);
      v.env.forEach((e, k) => {
        f[o + 5 + k * 3] = e.stage;
        f[o + 6 + k * 3] = Math.min(1, e.t);
        f[o + 7 + k * 3] = e.value;
      });
      for (let l = 0; l < 4; l++) f[o + 17 + l] = v.lfoPhase[l];
    });
    for (let i = this.voices.length; i < numVoices; i++) f[layout.voices + i * layout.voiceStride] = -1;

    // A rough picture of the oscillator for the scope
    const hz = nv ? 440 * Math.pow(2, (nv.note - 69) / 12) : 0;
    f[3] = hz;
    const shape = f[layout.live + specs.find((s) => s.key === "oscShape")!.index];
    const pw = toPlain(specs.find((s) => s.key === "oscPw")!, f[layout.live + specs.find((s) => s.key === "oscPw")!.index]);
    const level = nv ? nv.env[0].value : 0;
    for (let i = 0; i < layout.scopeSize; i++) {
      this.scopePhase = (this.scopePhase + hz / 48000) % 1;
      const saw = 2 * this.scopePhase - 1;
      const pulse = this.scopePhase < pw ? 1 : -1;
      f[layout.scope + i] = level * 0.6 * (Math.cos((shape * Math.PI) / 2) * saw + Math.sin((shape * Math.PI) / 2) * pulse);
    }
    f[4] = f[5] = level * 0.6;

    const bytes = new Uint8Array(f.buffer);
    let bin = "";
    for (let i = 0; i < bytes.length; i += 0x8000) bin += String.fromCharCode(...bytes.subarray(i, i + 0x8000));
    this.emit("frame", btoa(bin));
  }
}
