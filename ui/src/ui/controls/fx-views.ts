// Effect pictures.
//   chorus  the two delay sweeps, left and right in opposite directions
//   delay   the echoes: each bar is a repeat (left above the line, right below)
//   reverb  the tail: how long it rings and how big the room is

import { metrics, theme } from "../../theme/tokens";
import { Gfx } from "../core/gfx";
import { Rect } from "../core/geom";
import { Picture } from "./pictures";

/** Horizontal = rate, vertical = depth */
export class ChorusView extends Picture {
  constructor() {
    super("chorusDepth", "chorusRate", "chorus");
    this.activeWhen = () => this.store.plain("chorusOn") >= 0.5;
  }

  drawPicture(g: Gfx, b: Rect): void {
    const rate = this.store.livePlain("chorusRate");
    const depth = this.store.live("chorusDepth");
    const window = 4; // seconds shown
    const n = 300;
    const amp = (0.12 + 0.88 * depth) * (b.h / 2 - 8);
    const now = performance.now() / 1000;
    for (const side of [1, -1]) {
      const xs = new Float32Array(n);
      const ys = new Float32Array(n);
      for (let i = 0; i < n; i++) {
        const t = (i / (n - 1)) * window;
        const ph = (t * rate) % 1;
        const tri = 4 * Math.abs(ph - 0.5) - 1;
        xs[i] = b.x + (i / (n - 1)) * b.w;
        ys[i] = b.cy - side * tri * amp;
      }
      g.strokePath(Gfx.path(xs, ys), this.ink(), side === 1 ? 1 : 0.45);
    }
    // Where the sweep is now
    const ph = (now * rate) % 1;
    const tri = 4 * Math.abs(ph - 0.5) - 1;
    const x = b.x + ((ph / Math.max(rate, 1e-3)) % window) / window * b.w;
    g.dot(x, b.cy - tri * amp, metrics.dot, this.ink());
  }
}

/** Horizontal = time (or division when synced), vertical = feedback */
export class DelayView extends Picture {
  constructor(timeKey: "delayTime" | "delayDiv") {
    super("delayFeedback", timeKey, "delay");
    this.activeWhen = () => this.store.plain("delayOn") >= 0.5;
  }

  private seconds(): number {
    if (this.store.plain("delaySync") >= 0.5) {
      const choice = this.store.spec("delayDiv").choices[Math.round(this.store.plain("delayDiv"))] ?? "1/8";
      const beats = divisionBeats(choice);
      const bpm = this.store.frame?.bpm || this.store.plain("tempo");
      return (beats * 60) / bpm;
    }
    return this.store.livePlain("delayTime") / 1000;
  }

  drawPicture(g: Gfx, b: Rect): void {
    const time = this.seconds();
    const fb = this.store.livePlain("delayFeedback");
    const pingPong = this.store.plain("delayPingPong") >= 0.5;
    const window = 2.5;
    const color = this.ink();
    g.fill(new Rect(b.x, b.cy - 1, b.w, 2), theme().ink, metrics.opacity.track);
    // Dry hit at zero, then the repeats
    g.fill(new Rect(b.x, b.y + 4, 4, b.h - 8), theme().ink, 0.35);
    let level = 1;
    const half = b.h / 2 - 6;
    for (let k = 1; k < 64; k++) {
      const t = k * time;
      if (t > window || level < 0.01) break;
      const x = b.x + (t / window) * b.w;
      const h = Math.max(metrics.stroke, level * half);
      const w = 6;
      if (pingPong) {
        if (k % 2 === 1) g.fill(new Rect(x - w / 2, b.cy - h, w, h), color);
        else g.fill(new Rect(x - w / 2, b.cy, w, h), color);
      } else {
        g.fill(new Rect(x - w / 2, b.cy - h, w, h), color);
        g.fill(new Rect(x - w / 2, b.cy, w, h * 0.9), color, 0.6);
      }
      level *= fb;
    }
  }
}

/** Horizontal = decay time, vertical = size */
export class ReverbView extends Picture {
  private static noise = Array.from({ length: 400 }, (_, i) => {
    const v = Math.sin(i * 78.233 + 1.7) * 43758.5453;
    return v - Math.floor(v);
  });

  constructor() {
    super("reverbSize", "reverbDecay", "reverb");
    this.activeWhen = () => this.store.plain("reverbOn") >= 0.5;
  }

  drawPicture(g: Gfx, b: Rect): void {
    const decay = this.store.livePlain("reverbDecay");
    const size = this.store.live("reverbSize");
    const pre = this.store.plain("reverbPreDelay") / 1000;
    // Log time axis from 10 ms to 40 s so every decay length reads differently
    const tMin = 0.01;
    const tMax = 40;
    const xAt = (t: number) => b.x + (Math.log(Math.max(tMin, t) / tMin) / Math.log(tMax / tMin)) * b.w;
    const color = this.ink();
    const height = (0.35 + 0.65 * size) * (b.h - 6);
    const n = ReverbView.noise.length;
    const xs = new Float32Array(n);
    const ys = new Float32Array(n);
    for (let i = 0; i < n; i++) {
      const t = tMin * Math.pow(tMax / tMin, i / (n - 1));
      const after = t - pre;
      const env = after < 0 ? 0 : Math.pow(10, (-3 * after) / decay) * Math.min(1, after / 0.02 + 0.2);
      xs[i] = xAt(t);
      ys[i] = b.b - env * height * (0.55 + 0.45 * ReverbView.noise[i]);
    }
    g.fillPath(Gfx.path(xs, ys, { baseline: b.b }), color, metrics.opacity.fill * 1.5);
    g.strokePath(Gfx.path(xs, ys), color);
    // The -60 dB point
    g.fill(new Rect(xAt(decay + pre) - 1.5, b.b - 14, 3, 14), color);
    for (const [t, label] of [
      [0.1, "0.1 s"],
      [1, "1 s"],
      [10, "10 s"],
    ] as const)
      g.text(label, xAt(t), b.b + 18, { size: "small", align: "center", alpha: 0.35 });
  }
}

/** Musical division name -> length in quarter notes (matches Params.cpp) */
export function divisionBeats(name: string): number {
  const dotted = name.endsWith("d");
  const triplet = name.endsWith("t");
  const core = name.replace(/[dt]$/, "");
  const [num, den] = core.split("/").map(Number);
  let beats = (num / den) * 4;
  if (dotted) beats *= 1.5;
  if (triplet) beats *= 2 / 3;
  return beats;
}
