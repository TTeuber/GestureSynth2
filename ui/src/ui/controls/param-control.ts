// Base class for every parameter control. Handles the gesture vocabulary:
//
//   drag            vertical drag edits the vertical parameter; horizontal drag
//                   edits the horizontal one (2D controls lock to an axis until
//                   the drag clearly moves the other way too)
//   shift-drag      fine adjustment
//   double-click    type a value
//   alt/cmd-click   reset to default
//   wheel           nudge the vertical parameter
//   drop a source   create a modulation routing
//   drag a rail     change that routing's depth
//   with a source selected (routing view), dragging edits that source's depth
//
// Subclasses draw the control and say where its value axis lies so the
// modulation rails can be drawn alongside it.

import { formatValue, isBipolarRange, parseValue, toNorm } from "../../model/params";
import type { Routing } from "../../model/types";
import { metrics, sourceHue, theme } from "../../theme/tokens";
import type { Gfx } from "../core/gfx";
import { Rect, type Pt } from "../core/geom";
import { Node, type PointerInfo } from "../core/node";
import { root } from "../core/root";
import { ui } from "../state";
import { Menu, type MenuItem } from "./menu";

type DragMode = "value" | "mod" | "rail";

interface DragState {
  mode: DragMode;
  yEngaged: boolean;
  xEngaged: boolean;
  yAcc: number;
  xAcc: number;
  /** For rail drags: which routing */
  railSrc?: string;
  railKey?: string;
  railAxis?: "y" | "x";
}

const kEngage = 3;
const kSecondEngage = 14;

export abstract class ParamControl extends Node {
  /** Pixels of drag for a full sweep (vertical, and horizontal unless travelX is set) */
  travel = 220;
  travelX: number | null = null;
  /** Rails are drawn on this side of the value extent */
  railSideY: "right" | "left" = "right";
  /** Small handles inside a larger picture show modulation differently */
  showRails = true;
  /** Dragging up lowers the value (for curves that bend downward) */
  invertY = false;
  /** On a 2D control, a drop in the middle modulates the horizontal parameter instead of the vertical one */
  dropPrefersX = false;
  /** Shown dimmed (e.g. a free rate while tempo sync is on) unless this returns true */
  activeWhen: (() => boolean) | null = null;
  private drag: DragState | null = null;

  constructor(
    readonly yKey: string | null,
    readonly xKey: string | null = null,
    public label = "",
  ) {
    super();
    this.interactive = true;
    this.cursor = yKey && xKey ? "move" : xKey ? "ew-resize" : "ns-resize";
  }

  get store() {
    return ui.store;
  }

  /** The parameter that typing / wheel / reset act on first */
  get primaryKey(): string {
    return (this.yKey ?? this.xKey)!;
  }

  /** Area where the value is drawn; rails sit just outside it */
  abstract body(): Rect;

  /** y coordinates of norm=1 and norm=0 for the vertical parameter */
  yExtent(): [number, number] {
    const b = this.body();
    return [b.y, b.b];
  }

  /** x coordinates of norm=0 and norm=1 for the horizontal parameter */
  xExtent(): [number, number] {
    const b = this.body();
    return [b.x, b.r];
  }

  /** Where the readout is, for typing values in place */
  valueRect(): Rect {
    const b = this.body();
    return new Rect(b.x, b.y + b.h * 0.2, b.w, metrics.type.value + 8);
  }

  abstract drawControl(g: Gfx): void;

  isActive(): boolean {
    return this.activeWhen ? this.activeWhen() : true;
  }

  // --- Values ---------------------------------------------------------------------

  norm(key: string): number {
    return this.store.norm(key);
  }

  live(key: string): number {
    return this.store.live(key);
  }

  text(key: string): string {
    return formatValue(this.store.spec(key), this.store.plain(key));
  }

  isBipolar(key: string): boolean {
    return isBipolarRange(this.store.spec(key));
  }

  isDragging(): boolean {
    return this.drag !== null;
  }

  // --- Drawing -------------------------------------------------------------------

  override draw(g: Gfx): void {
    const dim = !this.isDragging() && ui.dimmed((s) => this.touchedBy(s), this.modKeys().length > 0);
    const inactive = !this.isActive();
    const alpha = (dim ? metrics.opacity.unselected : 1) * (inactive ? metrics.opacity.bypassed : 1);
    g.alpha(alpha, () => {
      this.drawControl(g);
      if (this.showRails) this.drawRails(g);
      this.drawDropHint(g);
    });
    // Waiting for a MIDI controller: accent underline (the accent marks what is being edited)
    const learning = this.store.midiLearning;
    if (learning !== null && (learning === this.yKey || learning === this.xKey)) {
      const b = this.body();
      g.fill(new Rect(b.x, b.b + 6, b.w, metrics.stroke), theme().accent);
    }
  }

  touchedBy(source: string): boolean {
    return [this.yKey, this.xKey].some((k) => k !== null && this.store.routing(source, k) !== undefined);
  }

  /** Fill colour for this control's value, following hover/drag state */
  fillColor(): string {
    const p = theme().panel;
    return this.isDragging() ? p.drag : this.hovered ? p.hover : p.base;
  }

  routings(key: string | null): Routing[] {
    return key ? this.store.routingsTo(key) : [];
  }

  private railRects(axis: "y" | "x"): { r: Routing; rect: Rect; key: string }[] {
    const key = axis === "y" ? this.yKey : this.xKey;
    if (!this.showRails) return [];
    const list = this.routings(key);
    const { width, gap, spacing } = metrics.rail;
    if (axis === "y") {
      const [top, bottom] = this.yExtent();
      const b = this.body();
      return list.map((r, i) => {
        const x = this.railSideY === "right" ? b.r + gap + i * spacing : b.x - gap - width - i * spacing;
        return { r, key: key!, rect: new Rect(x, top, width, bottom - top) };
      });
    }
    const [left, right] = this.xExtent();
    const b = this.body();
    return list.map((r, i) => ({ r, key: key!, rect: new Rect(left, b.b + gap + i * spacing, right - left, width) }));
  }

  private drawRails(g: Gfx): void {
    const focus = ui.focusSource();
    for (const axis of ["y", "x"] as const) {
      for (const { r, rect, key } of this.railRects(axis)) {
        const hue = sourceHue(r.src);
        const faded = focus !== null && focus !== r.src;
        g.alpha(faded ? 0.35 : 1, () => {
          // Track: shows "something modulates this" before showing how much
          g.fill(rect, theme().ink, metrics.opacity.track);
          if (r.bypass) return;
          const base = this.norm(key);
          const lo = Math.max(0, Math.min(1, r.bipolar ? base - Math.abs(r.depth) : Math.min(base, base + r.depth)));
          const hi = Math.max(0, Math.min(1, r.bipolar ? base + Math.abs(r.depth) : Math.max(base, base + r.depth)));
          const live = this.live(key);
          if (axis === "y") {
            const y0 = rect.b - hi * rect.h;
            const y1 = rect.b - lo * rect.h;
            g.fill(new Rect(rect.x, y0, rect.w, Math.max(metrics.stroke, y1 - y0)), hue.base);
            const ly = rect.b - live * rect.h;
            g.fill(new Rect(rect.x, ly - 1.5, rect.w, 3), theme().bg);
          } else {
            const x0 = rect.x + lo * rect.w;
            const x1 = rect.x + hi * rect.w;
            g.fill(new Rect(x0, rect.y, Math.max(metrics.stroke, x1 - x0), rect.h), hue.base);
            const lx = rect.x + live * rect.w;
            g.fill(new Rect(lx - 1.5, rect.y, 3, rect.h), theme().bg);
          }
        });
      }
    }
  }

  /** While a source hovers, preview the rail it would add */
  private drawDropHint(g: Gfx): void {
    const d = root().modDrag;
    if (!d || d.target !== this) return;
    const key = this.modDropKey(d.p);
    if (!key) return;
    const hue = sourceHue(d.source).base;
    const b = this.body();
    g.strokeRect(b.expand(4), hue, 0.4, metrics.stroke);
    if (!this.showRails) return;
    const { width, gap, spacing } = metrics.rail;
    if (key === this.yKey) {
      const n = this.routings(this.yKey).length;
      const [top, bottom] = this.yExtent();
      const x = this.railSideY === "right" ? b.r + gap + n * spacing : b.x - gap - width - n * spacing;
      g.fill(new Rect(x, top, width, bottom - top), hue);
    } else {
      const n = this.routings(this.xKey).length;
      const [left, right] = this.xExtent();
      g.fill(new Rect(left, b.b + gap + n * spacing, right - left, width), hue);
    }
  }

  // --- Modulation drop target -------------------------------------------------------------

  modKeys(): string[] {
    return [this.yKey, this.xKey].filter((k): k is string => k !== null && this.store.canModulate(k));
  }

  override acceptsModDrop(): boolean {
    return this.modKeys().length > 0;
  }

  /**
   * On a 2D control the edges pick the axis, matching where its rail will
   * appear: the right edge is the vertical parameter, the bottom edge the
   * horizontal one. The middle takes the preferred one.
   */
  override modDropKey(p: Pt): string | null {
    const keys = this.modKeys();
    if (keys.length <= 1) return keys[0] ?? null;
    const b = this.body();
    if (p.x > b.x + b.w * 0.82) return this.yKey;
    if (p.y > b.y + b.h * 0.75) return this.xKey;
    return this.dropPrefersX ? this.xKey : this.yKey;
  }

  override onModDrop(source: string, p: Pt): void {
    const key = this.modDropKey(p);
    if (!key || this.store.routing(source, key)) return;
    this.store.beginModGesture();
    this.store.setModDepth(source, key, 0.25);
    this.store.endModGesture();
  }

  // --- Pointer ----------------------------------------------------------------------------------

  private hitRail(p: Pt): { src: string; key: string; axis: "y" | "x" } | null {
    for (const axis of ["y", "x"] as const)
      for (const { r, rect, key } of this.railRects(axis)) if (rect.expand(3, 3).contains(p)) return { src: r.src, key, axis };
    return null;
  }

  override hitRect(): Rect {
    // Include the rails so they can be grabbed
    const n = Math.max(this.routings(this.yKey).length, 0);
    const m = Math.max(this.routings(this.xKey).length, 0);
    const { gap, spacing, width } = metrics.rail;
    const extraR = n ? gap + n * spacing + width : 0;
    const extraB = m ? gap + m * spacing + width : 0;
    const r = this.rect;
    return this.railSideY === "right" ? new Rect(r.x, r.y, r.w + extraR, r.h + extraB) : new Rect(r.x - extraR, r.y, r.w + extraR, r.h + extraB);
  }

  override onPointerDown(e: PointerInfo): boolean {
    if (e.button !== 0) return false;
    if (e.alt || e.meta) {
      for (const k of [this.yKey, this.xKey]) if (k) this.store.resetToDefault(k);
      return false;
    }
    if (e.clicks >= 2) {
      this.beginTextEdit();
      return false;
    }

    const rail = this.hitRail(e);
    if (rail) {
      this.store.beginModGesture();
      this.drag = { mode: "rail", yEngaged: false, xEngaged: false, yAcc: 0, xAcc: 0, railSrc: rail.src, railKey: rail.key, railAxis: rail.axis };
      return true;
    }

    const sel = ui.selectedSource;
    if (sel && this.modKeys().length > 0) {
      this.store.beginModGesture();
      this.drag = { mode: "mod", yEngaged: false, xEngaged: false, yAcc: 0, xAcc: 0 };
      return true;
    }

    if (!this.isActive() && !this.allowDragWhenInactive()) return false;
    this.drag = { mode: "value", yEngaged: false, xEngaged: false, yAcc: 0, xAcc: 0 };
    return true;
  }

  allowDragWhenInactive(): boolean {
    return true;
  }

  override onPointerMove(e: PointerInfo): void {
    const d = this.drag;
    if (!d) return;
    const fine = e.shift ? 0.15 : 1;
    const dyNorm = (-e.my / this.travel) * fine * (this.invertY ? -1 : 1);
    const dxNorm = (e.mx / (this.travelX ?? this.travel)) * fine;

    if (d.mode === "rail") {
      const r = this.store.routing(d.railSrc!, d.railKey!);
      if (!r) return;
      const delta = d.railAxis === "y" ? dyNorm : dxNorm;
      this.store.setModDepth(r.src, r.dst, r.depth + delta);
      return;
    }

    // Axis engagement: a 2D control starts on whichever axis moves first
    const two = this.yKey !== null && this.xKey !== null;
    const ay = Math.abs(e.dy);
    const ax = Math.abs(e.dx);
    if (!two) {
      d.yEngaged = this.yKey !== null;
      d.xEngaged = this.xKey !== null;
    } else {
      const either = d.yEngaged || d.xEngaged;
      if (!d.yEngaged && ay >= (either ? kSecondEngage : kEngage) && ay >= ax * (either ? 0.5 : 1)) d.yEngaged = true;
      if (!d.xEngaged && ax >= (either ? kSecondEngage : kEngage) && ax >= ay * (either ? 0.5 : 1)) d.xEngaged = true;
    }

    if (d.mode === "mod") {
      const src = ui.selectedSource;
      if (!src) return;
      for (const [key, engaged, delta] of [
        [this.yKey, d.yEngaged, dyNorm],
        [this.xKey, d.xEngaged, dxNorm],
      ] as const) {
        if (!key || !engaged || !this.store.canModulate(key)) continue;
        const r = this.store.routing(src, key);
        this.store.setModDepth(src, key, (r?.depth ?? 0) + delta);
      }
      return;
    }

    for (const [key, engaged, delta] of [
      [this.yKey, d.yEngaged, dyNorm],
      [this.xKey, d.xEngaged, dxNorm],
    ] as const) {
      if (!key || !engaged) continue;
      if (!this.store.isGesturing(key)) {
        this.store.beginGesture(key);
      }
      this.applyDelta(key, delta, d, key === this.yKey ? "y" : "x");
    }
  }

  /** Discrete parameters accumulate drag until they cross a step */
  private applyDelta(key: string, delta: number, d: DragState, axis: "y" | "x"): void {
    const s = this.store.spec(key);
    if (s.kind === "float") {
      this.store.setNorm(key, this.store.norm(key) + delta);
      return;
    }
    const steps = s.max - s.min;
    const acc = (axis === "y" ? d.yAcc : d.xAcc) + delta * Math.max(1, steps / 4) * (steps > 0 ? 1 : 0);
    const stepSize = 1 / Math.max(1, steps);
    if (Math.abs(acc) >= stepSize) {
      const n = Math.trunc(acc / stepSize);
      this.store.setNorm(key, this.store.norm(key) + n * stepSize);
      const rest = acc - n * stepSize;
      if (axis === "y") d.yAcc = rest;
      else d.xAcc = rest;
    } else if (axis === "y") d.yAcc = acc;
    else d.xAcc = acc;
  }

  override onPointerUp(): void {
    const d = this.drag;
    this.drag = null;
    if (!d) return;
    if (d.mode === "value") {
      for (const k of [this.yKey, this.xKey]) if (k) this.store.endGesture(k);
    } else this.store.endModGesture();
  }

  override onWheel(e: PointerInfo, deltaY: number): void {
    const key = this.primaryKey;
    const s = this.store.spec(key);
    const step = s.kind === "float" ? (e.shift ? 0.002 : 0.01) : 1 / Math.max(1, s.max - s.min);
    this.store.setNorm(key, this.store.norm(key) - Math.sign(deltaY) * step);
  }

  override onContextMenu(e: PointerInfo): void {
    const items: MenuItem[] = [];
    const keys = [this.yKey, this.xKey].filter((k): k is string => k !== null);
    for (const key of keys) {
      const s = this.store.spec(key);
      const prefix = keys.length > 1 ? `${s.label}: ` : "";
      items.push({ label: `${prefix}type a value`, action: () => this.beginTextEdit(key), gap: items.length > 0 });
      items.push({ label: `${prefix}reset`, action: () => this.store.resetToDefault(key) });
      const cc = this.store.ccFor(key);
      if (cc !== null) items.push({ label: `${prefix}forget midi cc ${cc}`, action: () => this.store.midiForget(key) });
      else items.push({ label: `${prefix}midi learn`, action: () => this.store.midiLearn(key) });
      for (const r of this.store.routingsTo(key)) {
        const hue = sourceHue(r.src).base;
        const name = this.store.sourceSpec(r.src)?.label ?? r.src;
        items.push({ label: `${name}: ${r.bipolar ? "make one-way" : "make two-way"}`, color: hue, gap: true, action: () => this.store.setModFlag(r.src, r.dst, "bipolar", !r.bipolar) });
        items.push({ label: `${name}: ${r.bypass ? "enable" : "bypass"}`, color: hue, action: () => this.store.setModFlag(r.src, r.dst, "bypass", !r.bypass) });
        items.push({ label: `${name}: remove`, color: hue, action: () => this.store.removeMod(r.src, r.dst) });
      }
    }
    Menu.open(items, e);
  }

  beginTextEdit(key = this.primaryKey): void {
    const s = this.store.spec(key);
    root().editText(this.valueRect(), formatValue(s, this.store.plain(key)), (text) => {
      const v = parseValue(s, text);
      if (v !== null) this.store.setNorm(key, toNorm(s, v));
    });
  }
}
