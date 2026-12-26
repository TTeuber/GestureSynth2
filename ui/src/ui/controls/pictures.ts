// Picture controls: each draws what its parameters do to the sound, and is
// dragged directly (horizontal = one parameter, vertical = another). They
// show the live, modulated value, so they move when something modulates them.

import { formatValue } from "../../model/params";
import { metrics, theme, type Hue } from "../../theme/tokens";
import { Gfx } from "../core/gfx";
import { Rect } from "../core/geom";
import { ParamControl } from "./param-control";

export abstract class Picture extends ParamControl {
  constructor(
    yKey: string | null,
    xKey: string | null,
    label: string,
    readonly hue?: () => Hue,
  ) {
    super(yKey, xKey, label);
  }

  body(): Rect {
    return this.rect.withTrimmedTop(metrics.caption);
  }

  override layout(): void {
    const b = this.body();
    this.travel = Math.max(120, b.h);
    this.travelX = Math.max(120, b.w);
  }

  override valueRect(): Rect {
    return new Rect(this.rect.cx, this.rect.y, this.rect.w / 2, metrics.caption - 4);
  }

  /** Stroke colour: the owner's hue, brighter when hovered or dragged */
  ink(): string {
    const h = this.hue ? this.hue() : theme().panel;
    return this.isDragging() ? h.drag : this.hovered ? h.hover : h.base;
  }

  drawControl(g: Gfx): void {
    this.drawCaption(g);
    this.drawPicture(g, this.body());
  }

  abstract drawPicture(g: Gfx, b: Rect): void;

  readout(): string {
    const parts: string[] = [];
    for (const key of [this.xKey, this.yKey]) {
      if (!key) continue;
      const s = this.store.spec(key);
      parts.push(`${s.label} ${formatValue(s, this.store.plain(key))}`);
    }
    return parts.join("   ");
  }

  drawCaption(g: Gfx): void {
    const r = this.rect;
    const y = r.y + 18;
    const active = this.hovered || this.isDragging();
    const readout = this.readout();
    const fits = g.measure(this.label, "label") + 14 + g.measure(readout, "small") <= r.w;
    // Narrow pictures swap the name for the readout while being touched
    if (fits || !active) g.text(this.label, r.x, y, { size: "label" });
    if (fits) g.text(readout, r.r, y, { size: "small", align: "right", alpha: active ? 1 : metrics.opacity.inactiveText });
    else if (active) g.text(readout, r.x, y, { size: "small" });
  }

  /** Stroke a trace with a faint fill between it and `baseline` */
  trace(g: Gfx, xs: Float32Array, ys: Float32Array, baseline: number, color = this.ink()): void {
    g.fillPath(Gfx.path(xs, ys, { baseline }), color, metrics.opacity.fill);
    g.strokePath(Gfx.path(xs, ys), color);
  }
}

// --- DCO -------------------------------------------------------------------------------

/** One saw/pulse blend: horizontal = shape, vertical = pulse width. Height follows the level. */
export class WaveView extends Picture {
  constructor() {
    super("oscPw", "oscShape", "dco");
  }

  drawPicture(g: Gfx, b: Rect): void {
    const shape = this.store.livePlain("oscShape");
    const pw = this.store.livePlain("oscPw");
    const level = Math.max(0.12, this.store.livePlain("oscLevel"));
    const sawG = Math.cos((shape * Math.PI) / 2);
    const pulseG = Math.sin((shape * Math.PI) / 2);
    const n = 320;
    const xs = new Float32Array(n);
    const ys = new Float32Array(n);
    const amp = b.h * 0.4 * level;
    for (let i = 0; i < n; i++) {
      const t = i / (n - 1);
      const ph = (t * 2) % 1;
      const saw = 2 * ph - 1;
      const pulse = (ph < pw ? 1 : -1) - (2 * pw - 1);
      const v = (saw * sawG + pulse * pulseG) / 1.25;
      xs[i] = b.x + t * b.w;
      ys[i] = b.cy - Math.max(-1.1, Math.min(1.1, v)) * amp;
    }
    this.trace(g, xs, ys, b.cy);
  }
}

/** Sub oscillator: horizontal = shape (sine, triangle, square, saw), vertical = level */
export class SubView extends Picture {
  constructor() {
    super("subLevel", "subShape", "sub");
  }

  static sample(ph: number, shape: number): number {
    const s = Math.max(0, Math.min(3, shape * 3));
    const seg = Math.min(2, Math.floor(s));
    const frac = s - seg;
    const wave = (w: number): number => {
      switch (w) {
        case 0:
          return Math.sin(2 * Math.PI * ph);
        case 1:
          return ph < 0.5 ? 4 * ph - 1 : 3 - 4 * ph;
        case 2:
          return ph < 0.5 ? 1 : -1;
        default:
          return 2 * ph - 1;
      }
    };
    return wave(seg) * (1 - frac) + wave(seg + 1) * frac;
  }

  drawPicture(g: Gfx, b: Rect): void {
    const shape = this.store.livePlain("subShape");
    const level = this.store.livePlain("subLevel");
    const n = 200;
    const xs = new Float32Array(n);
    const ys = new Float32Array(n);
    const amp = Math.max(metrics.stroke / 2, b.h * 0.4 * level);
    for (let i = 0; i < n; i++) {
      const t = i / (n - 1);
      xs[i] = b.x + t * b.w;
      // Triangle starts at its trough; shift so every shape starts at zero
      ys[i] = b.cy - SubView.sample((t + 0.25 * (shape > 0.2 && shape < 0.5 ? 1 : 0)) % 1, shape) * amp;
    }
    this.trace(g, xs, ys, b.cy);
  }
}

/** Noise: horizontal = tone (dark to bright), vertical = level */
export class NoiseView extends Picture {
  private seed = new Float32Array(240).map(() => Math.random() * 2 - 1);
  private frame = 0;

  constructor() {
    super("noiseLevel", "noiseTone", "noise");
  }

  drawPicture(g: Gfx, b: Rect): void {
    const tone = this.store.livePlain("noiseTone");
    const level = this.store.livePlain("noiseLevel");
    const playing = (this.store.frame?.activeVoices ?? 0) > 0 && level > 0.001;
    if (playing) this.frame++;
    const n = this.seed.length;
    const xs = new Float32Array(n);
    const ys = new Float32Array(n);
    const a = 0.04 + 0.96 * tone * tone;
    const amp = Math.max(metrics.stroke / 2, b.h * 0.42 * level);
    let s = 0;
    // Warm up the smoother so the trace doesn't start at zero
    for (let i = 0; i < 40; i++) s += a * (this.seed[(i * 7 + this.frame) % n] - s);
    for (let i = 0; i < n; i++) {
      s += a * (this.seed[(i + this.frame * 3) % n] - s);
      const norm = Math.sqrt((2 - a) / a) * 0.5;
      xs[i] = b.x + (i / (n - 1)) * b.w;
      ys[i] = b.cy - Math.max(-1, Math.min(1, s * norm)) * amp;
    }
    this.trace(g, xs, ys, b.cy);
  }
}

/** Unison: each square is one voice of the stack. Up/down = detune, left/right = stereo spread. */
export class UnisonView extends Picture {
  constructor() {
    super("uniDetune", "uniSpread", "unison");
  }

  drawPicture(g: Gfx, b: Rect): void {
    const n = Math.round(this.store.plain("uniVoices"));
    const detune = this.store.live("uniDetune");
    const spread = this.store.livePlain("uniSpread");
    const color = this.ink();
    g.fill(new Rect(b.x, b.cy - 1, b.w, 2), theme().ink, metrics.opacity.track);
    g.fill(new Rect(b.cx - 1, b.y, 2, b.h), theme().ink, metrics.opacity.track);
    for (let u = 0; u < n; u++) {
      const pos = n === 1 ? 0 : (u / (n - 1)) * 2 - 1;
      const x = b.cx + pos * spread * b.w * 0.42;
      const y = b.cy - pos * detune * b.h * 0.42;
      g.handle(x, y, color, metrics.handle + 3);
    }
  }
}

/** Vibrato: a pitch trace over time. Horizontal = rate, vertical = depth; the delay fades it in. */
export class VibratoView extends Picture {
  constructor() {
    super("vibDepth", "vibRate", "vibrato");
  }

  drawPicture(g: Gfx, b: Rect): void {
    const rate = this.store.livePlain("vibRate");
    const depth = this.store.live("vibDepth");
    const delay = this.store.plain("vibDelay");
    const window = 2.0;
    const n = 400;
    const xs = new Float32Array(n);
    const ys = new Float32Array(n);
    const amp = Math.max(metrics.stroke / 2, depth * b.h * 0.42);
    for (let i = 0; i < n; i++) {
      const t = (i / (n - 1)) * window;
      const fade = delay > 0.001 ? Math.max(0, Math.min(1, (t - 0.5 * delay) / (0.5 * delay))) : 1;
      xs[i] = b.x + (i / (n - 1)) * b.w;
      ys[i] = b.cy - Math.sin(2 * Math.PI * rate * t) * amp * fade;
    }
    g.strokePath(Gfx.path(xs, ys), this.ink());
  }
}

// --- Filter ------------------------------------------------------------------------------

const kFMin = 20;
const kFMax = 20000;
const kDbTop = 24;
const kDbBottom = -60;

function mag2(re: number, im: number): number {
  return re * re + im * im;
}

/** Magnitude response of the voice filters at f, matching the engine's topologies */
export function filterResponseDb(f: number, cutoff: number, reso: number, slope24: boolean, hpf: number): number {
  let gain: number;
  if (slope24) {
    // Ladder: G = 1 / (1 + jw); H = (1 + k/2) G^4 / (1 + k G^4)
    const w = f / cutoff;
    const k = 4.15 * reso;
    // G^4 via polar form: |G| = 1/sqrt(1+w^2), arg G = -atan(w)
    const m = Math.pow(1 / Math.sqrt(1 + w * w), 4);
    const a = -4 * Math.atan(w);
    const gRe = m * Math.cos(a);
    const gIm = m * Math.sin(a);
    const comp = 1 + 0.5 * k;
    gain = Math.sqrt(mag2(gRe * comp, gIm * comp) / mag2(1 + k * gRe, k * gIm));
  } else {
    const w = f / cutoff;
    const k = 2 * (1 - 0.985 * reso);
    gain = 1 / Math.sqrt(mag2(1 - w * w, k * w));
  }
  const wh = f / hpf;
  const hp = (wh * wh) / Math.sqrt(mag2(1 - wh * wh, 1.5 * wh));
  return 20 * Math.log10(Math.max(1e-6, gain * hp));
}

/** The filter's response: horizontal = cutoff, vertical = resonance. The small square is the high-pass. */
export class FilterView extends Picture {
  constructor() {
    super("reso", "cutoff", "filter");
    this.dropPrefersX = true;
  }

  freqToX(b: Rect, f: number): number {
    return b.x + (Math.log(f / kFMin) / Math.log(kFMax / kFMin)) * b.w;
  }

  dbToY(b: Rect, db: number): number {
    const t = (kDbTop - Math.max(kDbBottom, Math.min(kDbTop, db))) / (kDbTop - kDbBottom);
    return b.y + t * b.h;
  }

  override readout(): string {
    const parts = [super.readout()];
    const s = this.store.spec("hpfCutoff");
    parts.push(`hpf ${formatValue(s, this.store.plain("hpfCutoff"))}`);
    return parts.join("   ");
  }

  drawPicture(g: Gfx, b: Rect): void {
    const cutoff = this.store.livePlain("cutoff");
    const reso = this.store.livePlain("reso");
    const hpf = this.store.livePlain("hpfCutoff");
    const slope24 = Math.round(this.store.plain("filterType")) === 0;
    const n = 260;
    const xs = new Float32Array(n);
    const ys = new Float32Array(n);
    for (let i = 0; i < n; i++) {
      const t = i / (n - 1);
      const f = kFMin * Math.pow(kFMax / kFMin, t);
      xs[i] = b.x + t * b.w;
      ys[i] = this.dbToY(b, filterResponseDb(f, cutoff, reso, slope24, hpf));
    }
    this.trace(g, xs, ys, b.b);

    // Decade marks along the top, quiet (the bottom edge is where rails go)
    for (const [f, label] of [
      [100, "100"],
      [1000, "1k"],
      [10000, "10k"],
    ] as const)
      g.text(label, this.freqToX(b, f), b.y + 14, { size: "small", align: "center", alpha: 0.35 });

    const hx = this.freqToX(b, cutoff);
    const hy = this.dbToY(b, filterResponseDb(cutoff, cutoff, reso, slope24, hpf));
    g.handle(hx, hy, this.ink());
  }
}

/** The high-pass handle that rides on the filter picture */
export class HpfHandle extends ParamControl {
  constructor(readonly view: FilterView) {
    super(null, "hpfCutoff", "hpf");
    this.showRails = false;
  }

  private pos(): { x: number; y: number } {
    const b = this.view.body();
    const hpf = this.store.livePlain("hpfCutoff");
    const cutoff = this.store.livePlain("cutoff");
    const reso = this.store.livePlain("reso");
    const slope24 = Math.round(this.store.plain("filterType")) === 0;
    return { x: this.view.freqToX(b, hpf), y: this.view.dbToY(b, filterResponseDb(hpf, cutoff, reso, slope24, hpf)) };
  }

  body(): Rect {
    const p = this.pos();
    return new Rect(p.x - 9, p.y - 9, 18, 18);
  }

  override hitRect(): Rect {
    return this.body().expand(8);
  }

  override hitTest(p: { x: number; y: number }): ParamControl | null {
    return this.visible && this.hitRect().contains(p) ? this : null;
  }

  override layout(): void {
    const b = this.view.body();
    // The high-pass range (20 Hz - 4 kHz) covers ~77% of the picture's log axis
    this.travelX = b.w * (Math.log(200) / Math.log(1000));
  }

  drawControl(g: Gfx): void {
    const p = this.pos();
    const h = theme().panel;
    const color = this.isDragging() ? h.drag : this.hovered ? h.hover : h.base;
    g.strokeRect(new Rect(p.x - 7, p.y - 7, 14, 14), color);
  }
}
