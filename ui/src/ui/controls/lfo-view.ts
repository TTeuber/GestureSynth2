// LFO shape editor, drawn in the LFO hue.
//   drag a square      move that point (the end points only move up and down)
//   click empty space  add a point there and drag it
//   double-click       remove a point
//   drag a segment     bend it
//   shift              snap to a grid
// Dots show where each voice's LFO is in its cycle. Sample & hold and drift
// modes draw what they do instead, and aren't edited.

import { bendCurve, formatValue } from "../../model/params";
import type { LfoPoint } from "../../model/types";
import { metrics, sourceHue } from "../../theme/tokens";
import { Gfx } from "../core/gfx";
import { Rect, type Pt } from "../core/geom";
import { Node, type PointerInfo } from "../core/node";
import { root } from "../core/root";
import { ui } from "../state";

export function evalShape(points: LfoPoint[], x: number): number {
  if (!points.length) return 0;
  if (x <= points[0][0]) return points[0][1];
  for (let i = 0; i + 1 < points.length; i++) {
    const [ax, ay, ac] = points[i];
    const [bx, by] = points[i + 1];
    if (x >= ax && x < bx) return ay + (by - ay) * bendCurve((x - ax) / (bx - ax), ac);
  }
  return points[points.length - 1][1];
}

// Deterministic pseudo-random values for drawing s&h / drift
const kRandom = Array.from({ length: 64 }, (_, i) => Math.sin(i * 12.9898 + 4.1414) * 43758.5453).map((v) => (v - Math.floor(v)) * 2 - 1);

/** Value of the LFO at phase x as the engine produces it, for any mode */
export function lfoValueAt(lfo: number, x: number, cycles = 1): number {
  const mode = Math.round(ui.store.plain(`lfo${lfo + 1}Mode`));
  const pos = x * cycles;
  const cycle = Math.floor(pos);
  if (mode === 1) return kRandom[(cycle + lfo * 7) % kRandom.length];
  if (mode === 2) {
    const t = pos - cycle;
    const a = kRandom[(cycle + lfo * 7) % kRandom.length];
    const b = kRandom[(cycle + 1 + lfo * 7) % kRandom.length];
    return a + (b - a) * t * t * (3 - 2 * t);
  }
  const offset = ui.store.plain(`lfo${lfo + 1}Phase`);
  return evalShape(ui.store.lfos[lfo] ?? [], (pos + offset) % 1);
}

type Drag = { kind: "point"; index: number } | { kind: "curve"; index: number; rising: boolean } | null;

export class LfoView extends Node {
  private drag: Drag = null;
  private hoverPoint = -1;
  private moved = false;

  constructor(
    readonly lfo: () => number,
    readonly label: () => string,
  ) {
    super();
    this.interactive = true;
    this.cursor = "crosshair";
  }

  hue() {
    return sourceHue(`lfo${this.lfo() + 1}`);
  }

  body(): Rect {
    return this.rect.withTrimmedTop(metrics.caption);
  }

  private mode(): number {
    return Math.round(ui.store.plain(`lfo${this.lfo() + 1}Mode`));
  }

  private points(): LfoPoint[] {
    return ui.store.lfos[this.lfo()] ?? [];
  }

  private toScreen(b: Rect, p: LfoPoint): Pt {
    return { x: b.x + p[0] * b.w, y: b.cy - p[1] * (b.h / 2 - 8) };
  }

  private fromScreen(b: Rect, p: Pt, snap: boolean): [number, number] {
    let x = Math.max(0, Math.min(1, (p.x - b.x) / b.w));
    let y = Math.max(-1, Math.min(1, (b.cy - p.y) / (b.h / 2 - 8)));
    if (snap) {
      x = Math.round(x * 16) / 16;
      y = Math.round(y * 4) / 4;
    }
    return [x, y];
  }

  override draw(g: Gfx): void {
    const self = `lfo${this.lfo() + 1}`;
    const key = `${self}Rate`;
    const dim = ui.dimmed((s) => s === self || ui.store.routing(s, key) !== undefined, true);
    g.alpha(dim ? metrics.opacity.unselected : 1, () => this.drawLfo(g));
  }

  private drawLfo(g: Gfx): void {
    const hue = this.hue();
    const r = this.rect;
    const b = this.body();
    const l = this.lfo();
    g.text(this.label(), r.x, r.y + 18, { size: "label", color: hue.base });
    const rate = ui.store.plain(`lfo${l + 1}Sync`) >= 0.5 ? formatValue(ui.store.spec(`lfo${l + 1}Div`), ui.store.plain(`lfo${l + 1}Div`)) : formatValue(ui.store.spec(`lfo${l + 1}Rate`), ui.store.plain(`lfo${l + 1}Rate`));
    const hint =
      this.mode() === 0
        ? "drag a point to move it · click to add one · double-click to delete · drag a line to bend it"
        : this.mode() === 1
          ? "s&h: a new random value every cycle"
          : "drift: smooth random wander";
    g.text(`rate ${rate}`, r.r, r.y + 18, { size: "small", align: "right", alpha: metrics.opacity.inactiveText });
    g.text(hint, r.x, r.b + 20, { size: "small", alpha: metrics.opacity.inactiveText });

    g.fill(new Rect(b.x, b.cy - 1, b.w, 2), hue.base, metrics.opacity.track);

    const n = 300;
    const cycles = this.mode() === 0 ? 1 : 4;
    const xs = new Float32Array(n);
    const ys = new Float32Array(n);
    for (let i = 0; i < n; i++) {
      const t = i / (n - 1);
      xs[i] = b.x + t * b.w;
      ys[i] = b.cy - (this.mode() === 0 ? evalShape(this.points(), Math.min(t, 0.99999)) : lfoValueAt(l, Math.min(t, 0.99999), cycles)) * (b.h / 2 - 8);
    }
    g.fillPath(Gfx.path(xs, ys, { baseline: b.cy }), hue.base, metrics.opacity.fill);
    g.strokePath(Gfx.path(xs, ys), hue.base);

    if (this.mode() === 0) {
      this.points().forEach((p, i) => {
        const s = this.toScreen(b, p);
        const active = this.drag?.kind === "point" && this.drag.index === i;
        g.handle(s.x, s.y, active ? hue.drag : i === this.hoverPoint ? hue.hover : hue.lite);
      });
    }

    // Phase of every sounding voice (or of the global LFO)
    const f = ui.store.frame;
    if (f && this.mode() === 0) {
      // Reported phases already include the phase offset: they index the drawn shape
      const pts = this.points();
      const mark = (phase: number, alpha: number) => {
        const x = b.x + phase * b.w;
        const y = b.cy - evalShape(pts, Math.min(phase, 0.99999)) * (b.h / 2 - 8);
        g.dot(x, y, metrics.dot + 1, hue.lite, alpha);
      };
      let any = false;
      for (let v = 0; v < f.layout.numVoices; v++) {
        const voice = f.voice(v);
        if (!voice.active) continue;
        any = true;
        mark(voice.lfoPhase[l], v === f.newestVoice ? 1 : 0.4);
      }
      if (!any) mark(f.lfoPhase(l) % 1, 0.6);
    }
  }

  // --- Editing ----------------------------------------------------------------------

  private nearestPoint(p: Pt): number {
    const b = this.body();
    let best = -1;
    let bestD = 14;
    this.points().forEach((pt, i) => {
      const s = this.toScreen(b, pt);
      const d = Math.max(Math.abs(s.x - p.x), Math.abs(s.y - p.y));
      if (d < bestD) {
        bestD = d;
        best = i;
      }
    });
    return best;
  }

  private segmentAt(p: Pt): number {
    const pts = this.points();
    const b = this.body();
    const x = (p.x - b.x) / b.w;
    for (let i = 0; i + 1 < pts.length; i++) {
      if (x >= pts[i][0] && x < pts[i + 1][0]) {
        const y = b.cy - evalShape(pts, x) * (b.h / 2 - 8);
        return Math.abs(y - p.y) < 16 ? i : -1;
      }
    }
    return -1;
  }

  private commit(points: LfoPoint[]): void {
    ui.store.setLfoShape(this.lfo(), points, !this.moved);
    this.moved = true;
  }

  override onHoverMove(p: Pt): void {
    if (this.mode() !== 0) return;
    const i = this.nearestPoint(p);
    if (i !== this.hoverPoint) {
      this.hoverPoint = i;
      root().invalidate();
    }
    this.cursor = i >= 0 ? "move" : this.segmentAt(p) >= 0 ? "ns-resize" : "crosshair";
  }

  override onHover(over: boolean): void {
    if (!over) this.hoverPoint = -1;
  }

  override onPointerDown(e: PointerInfo): boolean {
    if (e.button !== 0 || this.mode() !== 0) return false;
    const b = this.body();
    if (!b.expand(10).contains(e)) return false;
    this.moved = false;
    ui.store.beginLfoGesture();
    const pts = this.points().map((p) => [...p] as LfoPoint);
    const i = this.nearestPoint(e);

    if (i >= 0 && e.clicks >= 2) {
      if (i > 0 && i < pts.length - 1) {
        pts.splice(i, 1);
        this.commit(pts);
      }
      ui.store.endLfoGesture();
      return false;
    }
    if (i >= 0) {
      this.drag = { kind: "point", index: i };
      return true;
    }
    const seg = this.segmentAt(e);
    if (seg >= 0) {
      this.drag = { kind: "curve", index: seg, rising: pts[seg + 1][1] >= pts[seg][1] };
      return true;
    }
    // Add a point
    const [x, y] = this.fromScreen(b, e, e.shift);
    let at = pts.findIndex((p) => p[0] > x);
    if (at <= 0) at = pts.length - 1;
    pts.splice(at, 0, [x, y, 0]);
    if (pts.length > 64) return false;
    this.commit(pts);
    this.drag = { kind: "point", index: at };
    return true;
  }

  override onPointerMove(e: PointerInfo): void {
    const d = this.drag;
    if (!d) return;
    const b = this.body();
    const pts = this.points().map((p) => [...p] as LfoPoint);
    if (d.kind === "point") {
      const [x, y] = this.fromScreen(b, e, e.shift);
      const i = d.index;
      const last = pts.length - 1;
      if (i === 0 || i === last) {
        pts[i][1] = y;
      } else {
        pts[i][0] = Math.max(pts[i - 1][0], Math.min(pts[i + 1][0], x));
        pts[i][1] = y;
      }
    } else {
      const sign = d.rising ? 1 : -1;
      const c = pts[d.index][2] + (-e.my / 140) * sign * (e.shift ? 0.25 : 1);
      pts[d.index][2] = Math.max(-1, Math.min(1, c));
    }
    this.commit(pts);
  }

  override onPointerUp(): void {
    this.drag = null;
    ui.store.endLfoGesture();
  }

  // Dropping a source on an LFO modulates its rate
  override acceptsModDrop(): boolean {
    return true;
  }

  override modDropKey(): string {
    return `lfo${this.lfo() + 1}Rate`;
  }

  override onModDrop(source: string): void {
    const key = this.modDropKey();
    if (ui.store.routing(source, key)) return;
    ui.store.beginModGesture();
    ui.store.setModDepth(source, key, 0.25);
    ui.store.endModGesture();
  }
}

/** Preset shapes, drawn as glyph buttons beside the editor */
export const lfoPresets: { name: string; points: LfoPoint[] }[] = [
  {
    name: "sine",
    points: [
      [0, 0, 0.45],
      [0.25, 1, -0.45],
      [0.5, 0, 0.45],
      [0.75, -1, -0.45],
      [1, 0, 0],
    ],
  },
  {
    name: "triangle",
    points: [
      [0, 0, 0],
      [0.25, 1, 0],
      [0.75, -1, 0],
      [1, 0, 0],
    ],
  },
  {
    name: "saw down",
    points: [
      [0, 1, 0],
      [1, -1, 0],
    ],
  },
  {
    name: "saw up",
    points: [
      [0, -1, 0],
      [1, 1, 0],
    ],
  },
  {
    name: "square",
    points: [
      [0, 1, 0],
      [0.5, 1, 0],
      [0.5, -1, 0],
      [1, -1, 0],
    ],
  },
  {
    name: "pluck",
    points: [
      [0, 1, 0.7],
      [1, -1, 0],
    ],
  },
];

export class LfoPresetButton extends Node {
  constructor(
    readonly lfo: () => number,
    readonly preset: (typeof lfoPresets)[number],
  ) {
    super();
    this.interactive = true;
    this.cursor = "pointer";
  }

  override draw(g: Gfx): void {
    const hue = sourceHue(`lfo${this.lfo() + 1}`);
    const b = this.rect.inset(4, 6);
    const n = 40;
    const xs = new Float32Array(n);
    const ys = new Float32Array(n);
    for (let i = 0; i < n; i++) {
      const t = i / (n - 1);
      xs[i] = b.x + t * b.w;
      ys[i] = b.cy - evalShape(this.preset.points, Math.min(t, 0.99999)) * (b.h / 2);
    }
    g.strokePath(Gfx.path(xs, ys), this.hovered ? hue.hover : hue.base, this.hovered ? 1 : 0.6);
  }

  override onPointerDown(e: PointerInfo): boolean {
    if (e.button !== 0) return false;
    ui.store.setLfoShape(
      this.lfo(),
      this.preset.points.map((p) => [...p] as LfoPoint),
      true,
    );
    ui.store.setNorm(`lfo${this.lfo() + 1}Mode`, 0);
    return false;
  }
}
