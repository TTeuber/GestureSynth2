// Envelope picture: the ADSR drawn as its shape, in the envelope's hue.
//   square handles   attack peak (time), decay end (time + sustain), release end (time)
//   drag a segment   bend its curve
//   dots             where every sounding voice is on the envelope right now
// Segment widths follow the (logarithmic) time parameters, so dragging a handle
// sideways moves it exactly with the pointer.

import { bendCurve, formatValue } from "../../model/params";
import { metrics, sourceHue, theme } from "../../theme/tokens";
import { Gfx } from "../core/gfx";
import { Rect, type Pt } from "../core/geom";
import { Node } from "../core/node";
import { ui } from "../state";
import { ParamControl } from "./param-control";

const kMinW = 0.02;
const kSpanW = 0.26;
const kSusW = 0.14;

interface EnvKeys {
  atk: string;
  dec: string;
  sus: string;
  rel: string;
  atkC: string;
  decC: string;
  relC: string;
}

interface Geometry {
  x0: number;
  xa: number;
  xd: number;
  xs: number;
  xr: number;
  top: number;
  bottom: number;
  sus: number;
}

export function envKeys(env: number): EnvKeys {
  const p = `env${env + 1}`;
  return { atk: `${p}Attack`, dec: `${p}Decay`, sus: `${p}Sustain`, rel: `${p}Release`, atkC: `${p}AttackCurve`, decC: `${p}DecayCurve`, relC: `${p}ReleaseCurve` };
}

/** Geometry of an envelope drawn in `b`, from normalised time values (or live ones) */
function geometry(b: Rect, k: EnvKeys, live: boolean): Geometry {
  const st = ui.store;
  const n = (key: string) => (live ? st.live(key) : st.norm(key));
  const w = b.w;
  const x0 = b.x;
  const xa = x0 + w * (kMinW + kSpanW * n(k.atk));
  const xd = xa + w * (kMinW + kSpanW * n(k.dec));
  const xs = xd + w * kSusW;
  const xr = xs + w * (kMinW + kSpanW * n(k.rel));
  const top = b.y + 8;
  const bottom = b.b - 2;
  return { x0, xa, xd, xs, xr, top, bottom, sus: live ? st.livePlain(k.sus) : st.plain(k.sus) };
}

/** Envelope shape as a path through `geom` */
export function envPath(geom: Geometry, k: EnvKeys, close: boolean): Path2D {
  const st = ui.store;
  const ac = st.plain(k.atkC);
  const dc = st.plain(k.decC);
  const rc = st.plain(k.relC);
  const xs: number[] = [];
  const ys: number[] = [];
  const h = geom.bottom - geom.top;
  const y = (v: number) => geom.bottom - v * h;
  const seg = (xA: number, xB: number, f: (t: number) => number, steps = 28) => {
    for (let i = 0; i <= steps; i++) {
      const t = i / steps;
      xs.push(xA + (xB - xA) * t);
      ys.push(y(f(t)));
    }
  };
  seg(geom.x0, geom.xa, (t) => bendCurve(t, ac));
  seg(geom.xa, geom.xd, (t) => geom.sus + (1 - geom.sus) * (1 - bendCurve(t, dc)));
  seg(geom.xd, geom.xs, () => geom.sus, 1);
  seg(geom.xs, geom.xr, (t) => geom.sus * (1 - bendCurve(t, rc)));
  return Gfx.path(xs, ys, close ? { baseline: geom.bottom } : undefined);
}

class EnvHandle extends ParamControl {
  constructor(
    readonly view: EnvView,
    readonly which: "atk" | "dec" | "rel",
  ) {
    const k = view.keys;
    super(which === "dec" ? k.sus : null, which === "atk" ? k.atk : which === "dec" ? k.dec : k.rel, "");
    this.showRails = false;
  }

  private pos(): Pt {
    const g = this.view.geom(false);
    const y = (v: number) => g.bottom - v * (g.bottom - g.top);
    if (this.which === "atk") return { x: g.xa, y: y(1) };
    if (this.which === "dec") return { x: g.xd, y: y(g.sus) };
    return { x: g.xr, y: g.bottom };
  }

  body(): Rect {
    const p = this.pos();
    return new Rect(p.x - 7, p.y - 7, 14, 14);
  }

  override hitRect(): Rect {
    return this.body().expand(9);
  }

  override hitTest(p: Pt): Node | null {
    return this.visible && this.hitRect().contains(p) ? this : null;
  }

  override layout(): void {
    const b = this.view.body();
    this.travelX = b.w * kSpanW;
    this.travel = b.h - 10;
  }

  drawControl(g: Gfx): void {
    const p = this.pos();
    const hue = this.view.hue();
    g.handle(p.x, p.y, this.isDragging() ? hue.drag : this.hovered ? hue.hover : theme().ink);
  }

  override isActive(): boolean {
    return true;
  }
}

/** Invisible strip over one segment; vertical drag bends that segment */
class EnvCurve extends ParamControl {
  constructor(
    readonly view: EnvView,
    readonly which: "atk" | "dec" | "rel",
  ) {
    const k = view.keys;
    super(which === "atk" ? k.atkC : which === "dec" ? k.decC : k.relC, null, "");
    this.showRails = false;
    this.invertY = which !== "atk";
    this.travel = 160;
    this.cursor = "ns-resize";
  }

  body(): Rect {
    const g = this.view.geom(false);
    const [a, b] = this.which === "atk" ? [g.x0, g.xa] : this.which === "dec" ? [g.xa, g.xd] : [g.xs, g.xr];
    return new Rect(a, g.top, Math.max(4, b - a), g.bottom - g.top);
  }

  override hitRect(): Rect {
    return this.body();
  }

  override hitTest(p: Pt): Node | null {
    return this.visible && this.hitRect().contains(p) ? this : null;
  }

  drawControl(): void {}
}

export class EnvView extends Node {
  readonly keys: EnvKeys;
  private readonly controls: ParamControl[];

  constructor(
    readonly env: number,
    readonly label: string,
  ) {
    super();
    this.keys = envKeys(env);
    this.interactive = false;
    // Curves first so the handles (drawn and hit-tested later) win where they overlap
    this.controls = [
      new EnvCurve(this, "atk"),
      new EnvCurve(this, "dec"),
      new EnvCurve(this, "rel"),
      new EnvHandle(this, "atk"),
      new EnvHandle(this, "dec"),
      new EnvHandle(this, "rel"),
    ];
    for (const c of this.controls) this.add(c);
  }

  hue() {
    return sourceHue(`env${this.env + 1}`);
  }

  body(): Rect {
    return this.rect.withTrimmedTop(metrics.caption);
  }

  geom(live: boolean): Geometry {
    return geometry(this.body(), this.keys, live);
  }

  override layout(): void {
    for (const c of this.controls) c.setRect(this.rect);
  }

  private readout(): string {
    const st = ui.store;
    const active = this.controls.find((c) => c.hovered || c.isDragging());
    const fmt = (key: string, label?: string) => `${label ?? st.spec(key).label} ${formatValue(st.spec(key), st.plain(key))}`;
    if (active) {
      const keys = [active.xKey, active.yKey].filter((k): k is string => k !== null);
      return keys.map((k) => fmt(k)).join("   ");
    }
    const k = this.keys;
    return [fmt(k.atk, "a"), fmt(k.dec, "d"), fmt(k.sus, "s"), fmt(k.rel, "r")].join("  ");
  }

  private modulated(): boolean {
    const k = this.keys;
    return [k.atk, k.dec, k.sus, k.rel].some((key) => ui.store.routingsTo(key).length > 0);
  }

  override draw(g: Gfx): void {
    const k = this.keys;
    const self = `env${this.env + 1}`;
    const dim = ui.dimmed((s) => s === self || [k.atk, k.dec, k.sus, k.rel].some((key) => ui.store.routing(s, key) !== undefined), true);
    g.alpha(dim ? metrics.opacity.unselected : 1, () => this.drawEnv(g));
  }

  private drawEnv(g: Gfx): void {
    const hue = this.hue();
    const r = this.rect;
    g.text(this.label, r.x, r.y + 18, { size: "label", color: hue.base });
    const active = this.controls.some((c) => c.hovered || c.isDragging());
    g.text(this.readout(), r.r, r.y + 18, { size: "small", align: "right", alpha: active ? 1 : metrics.opacity.inactiveText });

    const base = this.geom(false);
    g.fillPath(envPath(base, this.keys, true), hue.base, metrics.opacity.fill);
    g.strokePath(envPath(base, this.keys, false), hue.base);

    // Modulated times or sustain: the shape as the newest voice has it, in the modulator's hue
    if (this.modulated()) {
      const src = ui.store.routingsTo(this.keys.atk)[0] ?? ui.store.routingsTo(this.keys.dec)[0] ?? ui.store.routingsTo(this.keys.sus)[0] ?? ui.store.routingsTo(this.keys.rel)[0];
      g.strokePath(envPath(this.geom(true), this.keys, false), sourceHue(src.src).base, 0.7);
    }

    this.drawPlayheads(g, base);
    this.drawChildren(g);
  }

  private drawPlayheads(g: Gfx, geom: Geometry): void {
    const f = ui.store.frame;
    if (!f) return;
    const hue = this.hue();
    const h = geom.bottom - geom.top;
    const newest = f.newestVoice;
    for (let v = 0; v < f.layout.numVoices; v++) {
      const voice = f.voice(v);
      if (!voice.active) continue;
      const [stage, progress, value] = voice.env[this.env];
      let x: number;
      if (stage === 1) x = geom.x0 + progress * (geom.xa - geom.x0);
      else if (stage === 2) x = geom.xa + progress * (geom.xd - geom.xa);
      else if (stage === 3) x = (geom.xd + geom.xs) / 2;
      else if (stage === 4) x = geom.xs + progress * (geom.xr - geom.xs);
      else continue;
      const y = geom.bottom - value * h;
      g.dot(x, y, metrics.dot, hue.lite, v === newest ? 1 : 0.45);
    }
  }

  // Dropping a source on the picture modulates the stage under the pointer
  override acceptsModDrop(): boolean {
    return true;
  }

  override modDropKey(p: Pt): string {
    const g = this.geom(false);
    const k = this.keys;
    return p.x < g.xa ? k.atk : p.x < g.xd ? k.dec : p.x < g.xs ? k.sus : k.rel;
  }

  override onModDrop(source: string, p: Pt): void {
    const key = this.modDropKey(p);
    if (ui.store.routing(source, key)) return;
    ui.store.beginModGesture();
    ui.store.setModDepth(source, key, 0.25);
    ui.store.endModGesture();
  }

  override hitTest(p: Pt): Node | null {
    const hit = super.hitTest(p);
    if (hit) return hit;
    // Let drops land anywhere on the picture
    return this.rect.contains(p) && ui.isDraggingSource() ? this : null;
  }
}

/** A tiny envelope for source chips */
export function drawMiniEnv(g: Gfx, b: Rect, env: number, color: string): void {
  const k = envKeys(env);
  const geom = geometry(b, k, false);
  g.fillPath(envPath(geom, k, true), color, metrics.opacity.fill);
  g.strokePath(envPath(geom, k, false), color);
  const f = ui.store.frame;
  if (!f || f.newestVoice < 0) return;
  const voice = f.voice(f.newestVoice);
  if (!voice.active) return;
  const [stage, progress, value] = voice.env[env];
  const x =
    stage === 1 ? geom.x0 + progress * (geom.xa - geom.x0) : stage === 2 ? geom.xa + progress * (geom.xd - geom.xa) : stage === 3 ? (geom.xd + geom.xs) / 2 : geom.xs + progress * (geom.xr - geom.xs);
  if (stage > 0) g.dot(x, geom.bottom - value * (geom.bottom - geom.top), 4, color);
}
