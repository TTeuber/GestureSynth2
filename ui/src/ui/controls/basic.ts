// Small controls: option picker, stepper, toggle and pen dot.
//
//   picker   options in a row; the selected one is full ink and underlined
//   stepper  two triangles around a value (small integers)
//   toggle   outline when off, filled when on
//   pen dot  a track with a ring, for amounts that are never modulated

import { formatValue } from "../../model/params";
import { metrics, theme, type Hue } from "../../theme/tokens";
import type { Gfx } from "../core/gfx";
import { Rect, type Pt } from "../core/geom";
import { Node, type PointerInfo } from "../core/node";
import { root } from "../core/root";
import { ui } from "../state";
import { ParamControl } from "./param-control";

function hueOrPanel(h?: () => Hue): Hue {
  return h ? h() : theme().panel;
}

/** Switches can't be modulated, so they recede whenever modulation is the focus */
function drawSwitch(g: Gfx, fn: () => void): void {
  g.alpha(ui.dimmed(() => false, false) ? metrics.opacity.unselected : 1, fn);
}

/** Pick one of a choice parameter's options */
export class Picker extends Node {
  /** Draw the parameter name below the options */
  showName = true;

  constructor(
    readonly key: string,
    readonly labels?: string[],
    readonly hue?: () => Hue,
    readonly name?: string,
  ) {
    super();
    this.interactive = true;
    this.cursor = "pointer";
  }

  private options(): string[] {
    return this.labels ?? ui.store.spec(this.key).choices;
  }

  private slots(): Rect[] {
    const n = this.options().length;
    return this.rect.top(34).columns(new Array(n).fill(1));
  }

  private selected(): number {
    return Math.round(ui.store.plain(this.key));
  }

  override draw(g: Gfx): void {
    drawSwitch(g, () => this.drawBody(g));
  }

  private drawBody(g: Gfx): void {
    const hue = hueOrPanel(this.hue);
    const sel = this.selected();
    const opts = this.options();
    this.slots().forEach((r, i) => {
      const on = i === sel;
      const color = on ? hue.base : theme().ink;
      g.text(opts[i], r.cx, r.y + 22, { size: "label", align: "center", color, alpha: on ? 1 : metrics.opacity.inactiveText });
      if (on) {
        const w = g.measure(opts[i], "label");
        g.fill(new Rect(r.cx - w / 2, r.y + 29, w, metrics.stroke), color);
      }
    });
    if (this.showName) g.text(this.name ?? ui.store.spec(this.key).label, this.rect.cx, this.rect.y + 62, { size: "small", align: "center", alpha: metrics.opacity.readout });
  }

  override onPointerDown(e: PointerInfo): boolean {
    if (e.button !== 0) return false;
    this.pick(e);
    return true;
  }

  override onPointerMove(e: PointerInfo): void {
    this.pick(e);
  }

  private pick(p: Pt): void {
    const i = this.slots().findIndex((r) => p.x >= r.x && p.x < r.r);
    if (i < 0) return;
    const s = ui.store.spec(this.key);
    ui.store.setPlainValue(this.key, Math.min(s.max, s.min + i));
  }
}

/** Step an integer or choice parameter with two triangles */
export class Stepper extends Node {
  constructor(
    readonly key: string,
    readonly name?: string,
    readonly hue?: () => Hue,
  ) {
    super();
    this.interactive = true;
    this.cursor = "pointer";
  }

  override draw(g: Gfx): void {
    drawSwitch(g, () => this.drawBody(g));
  }

  private drawBody(g: Gfx): void {
    const r = this.rect;
    const hue = hueOrPanel(this.hue);
    const s = ui.store.spec(this.key);
    const v = ui.store.plain(this.key);
    const tw = 12;
    const th = 16;
    const y = r.y + 12;
    g.triangle(r.x, y, tw, th, "left", hue.base, v > s.min ? 1 : 0.3);
    g.triangle(r.r - tw, y, tw, th, "right", hue.base, v < s.max ? 1 : 0.3);
    g.text(formatValue(s, v), r.cx, y + th - 1, { size: "value", align: "center" });
    g.text(this.name ?? s.label, r.cx, r.y + 62, { size: "small", align: "center", alpha: metrics.opacity.readout });
  }

  override onPointerDown(e: PointerInfo): boolean {
    if (e.button !== 0) return false;
    const s = ui.store.spec(this.key);
    const v = Math.round(ui.store.plain(this.key));
    const dir = e.x < this.rect.cx ? -1 : 1;
    ui.store.setPlainValue(this.key, Math.max(s.min, Math.min(s.max, v + dir)));
    return false;
  }

  override onWheel(_e: PointerInfo, deltaY: number): void {
    const s = ui.store.spec(this.key);
    const v = Math.round(ui.store.plain(this.key));
    ui.store.setPlainValue(this.key, Math.max(s.min, Math.min(s.max, v - Math.sign(deltaY))));
  }
}

/** On/off: outline when off, filled when on, name to the right */
export class Toggle extends Node {
  constructor(
    readonly key: string,
    readonly name?: string,
    readonly hue?: () => Hue,
  ) {
    super();
    this.interactive = true;
    this.cursor = "pointer";
  }

  on(): boolean {
    return ui.store.plain(this.key) >= 0.5;
  }

  override draw(g: Gfx): void {
    drawSwitch(g, () => this.drawBody(g));
  }

  private drawBody(g: Gfx): void {
    const r = this.rect;
    const hue = hueOrPanel(this.hue);
    const size = 20;
    const box = new Rect(r.x, r.cy - size / 2, size, size);
    const color = this.hovered ? hue.hover : hue.base;
    if (this.on()) g.fill(box, color);
    else g.strokeRect(box, color);
    g.text(this.name ?? ui.store.spec(this.key).label, box.r + 10, r.cy + 6, { size: "label", alpha: this.on() ? 1 : metrics.opacity.readout });
  }

  override onPointerDown(e: PointerInfo): boolean {
    if (e.button !== 0) return false;
    ui.store.setNorm(this.key, this.on() ? 0 : 1);
    return false;
  }
}

/** Pen dot: a secondary amount that is not a modulation target */
export class PenDot extends ParamControl {
  constructor(
    key: string,
    label?: string,
    readonly hue?: () => Hue,
  ) {
    super(null, key, label);
    this.travel = 180;
  }

  body(): Rect {
    return new Rect(this.rect.x + 8, this.rect.y + 6, this.rect.w - 16, 12);
  }

  override valueRect(): Rect {
    return new Rect(this.rect.x, this.rect.y + 22, this.rect.w, 24);
  }

  drawControl(g: Gfx): void {
    const b = this.body();
    const key = this.xKey!;
    const hue = hueOrPanel(this.hue);
    const n = this.norm(key);
    const y = b.cy;
    const x = b.x + n * b.w;
    g.roundLine(b.x, y, b.r, y, theme().ink, 0.35);
    if (this.isBipolar(key)) g.line(b.cx, y, x, y, hue.base);
    else if (x > b.x) g.line(b.x, y, x, y, hue.base);
    g.ring(x, y, 7, this.isDragging() ? hue.drag : this.hovered ? hue.hover : hue.base);
    const name = this.label || this.store.spec(key).label;
    const active = this.hovered || this.isDragging();
    g.text(active ? `${name} ${this.text(key)}` : name, this.rect.cx, this.rect.y + 40, { size: "small", align: "center", alpha: active ? 1 : metrics.opacity.readout });
  }

  override hitRect(): Rect {
    return this.rect;
  }
}

/** A caption drawn in small text; used for little section names */
export class Caption extends Node {
  constructor(
    public textValue: string | (() => string),
    readonly align: "left" | "center" | "right" = "left",
    readonly color?: () => string,
  ) {
    super();
  }

  override draw(g: Gfx): void {
    const t = typeof this.textValue === "function" ? this.textValue() : this.textValue;
    const x = this.align === "left" ? this.rect.x : this.align === "right" ? this.rect.r : this.rect.cx;
    g.text(t, x, this.rect.y + 16, { size: "small", align: this.align, color: this.color?.(), alpha: metrics.opacity.readout });
  }
}

export function invalidate(): void {
  root().invalidate();
}
