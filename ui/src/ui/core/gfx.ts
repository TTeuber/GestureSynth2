// Thin drawing layer over Canvas 2D. All coordinates are reference units
// (the window is 1600 x 1000); the root sets up the scaling transform.

import { withAlpha } from "../../theme/color";
import { metrics, theme } from "../../theme/tokens";
import type { Rect } from "./geom";

export type TextSize = keyof typeof metrics.type;
export type Align = "left" | "center" | "right";

export interface TextOptions {
  size?: TextSize;
  color?: string;
  align?: Align;
  alpha?: number;
  baseline?: CanvasTextBaseline;
}

export class Gfx {
  /** Device pixels per reference unit (window scale * devicePixelRatio) */
  pixelScale = 1;

  constructor(readonly ctx: CanvasRenderingContext2D) {}

  font(size: TextSize): string {
    return `${metrics.weight[size]} ${metrics.type[size]}px ${metrics.font}`;
  }

  fill(r: Rect, color: string, alpha = 1): void {
    const c = this.ctx;
    c.fillStyle = alpha < 1 ? withAlpha(color, alpha) : color;
    c.fillRect(r.x, r.y, r.w, r.h);
  }

  strokeRect(r: Rect, color: string, alpha = 1, width: number = metrics.stroke): void {
    const c = this.ctx;
    c.strokeStyle = alpha < 1 ? withAlpha(color, alpha) : color;
    c.lineWidth = width;
    c.strokeRect(r.x + width / 2, r.y + width / 2, r.w - width, r.h - width);
  }

  line(x1: number, y1: number, x2: number, y2: number, color: string, alpha = 1, width: number = metrics.stroke): void {
    const c = this.ctx;
    c.strokeStyle = alpha < 1 ? withAlpha(color, alpha) : color;
    c.lineWidth = width;
    c.lineCap = "butt";
    c.beginPath();
    c.moveTo(x1, y1);
    c.lineTo(x2, y2);
    c.stroke();
  }

  text(str: string, x: number, y: number, o: TextOptions = {}): void {
    const c = this.ctx;
    c.font = this.font(o.size ?? "label");
    c.textAlign = o.align ?? "left";
    c.textBaseline = o.baseline ?? "alphabetic";
    const color = o.color ?? theme().ink;
    c.fillStyle = o.alpha !== undefined && o.alpha < 1 ? withAlpha(color, o.alpha) : color;
    c.fillText(str, x, y);
  }

  measure(str: string, size: TextSize = "label"): number {
    this.ctx.font = this.font(size);
    return this.ctx.measureText(str).width;
  }

  /**
   * The tile signature: text drawn in `color`, and again in the background
   * colour wherever it overlaps `fillRect`, so it reads on and off the fill.
   */
  invertedText(str: string, x: number, y: number, fillRect: Rect, o: TextOptions = {}): void {
    this.text(str, x, y, o);
    this.clip(fillRect, () => this.text(str, x, y, { ...o, color: theme().bg, alpha: 1 }));
  }

  clip(r: Rect, fn: () => void): void {
    const c = this.ctx;
    c.save();
    c.beginPath();
    c.rect(r.x, r.y, r.w, r.h);
    c.clip();
    fn();
    c.restore();
  }

  alpha(a: number, fn: () => void): void {
    const c = this.ctx;
    const prev = c.globalAlpha;
    c.globalAlpha = prev * a;
    fn();
    c.globalAlpha = prev;
  }

  /** Soft bloom for live traces; amount from the palette (0 = none) */
  glow(color: string, fn: () => void, strength = 1): void {
    const g = theme().glow * strength;
    if (g <= 0) {
      fn();
      return;
    }
    const c = this.ctx;
    c.save();
    c.shadowColor = withAlpha(color, 0.55);
    c.shadowBlur = g * this.pixelScale;
    fn();
    c.restore();
  }

  strokePath(path: Path2D, color: string, alpha = 1, width: number = metrics.stroke): void {
    const c = this.ctx;
    c.strokeStyle = alpha < 1 ? withAlpha(color, alpha) : color;
    c.lineWidth = width;
    c.lineCap = "butt";
    c.lineJoin = "miter";
    c.stroke(path);
  }

  fillPath(path: Path2D, color: string, alpha = 1): void {
    const c = this.ctx;
    c.fillStyle = alpha < 1 ? withAlpha(color, alpha) : color;
    c.fill(path);
  }

  /** Filled triangle inside the box, pointing in `dir` */
  triangle(x: number, y: number, w: number, h: number, dir: "left" | "right" | "up" | "down", color: string, alpha = 1): void {
    const c = this.ctx;
    c.fillStyle = alpha < 1 ? withAlpha(color, alpha) : color;
    c.beginPath();
    if (dir === "left") {
      c.moveTo(x + w, y);
      c.lineTo(x, y + h / 2);
      c.lineTo(x + w, y + h);
    } else if (dir === "right") {
      c.moveTo(x, y);
      c.lineTo(x + w, y + h / 2);
      c.lineTo(x, y + h);
    } else if (dir === "up") {
      c.moveTo(x, y + h);
      c.lineTo(x + w / 2, y);
      c.lineTo(x + w, y + h);
    } else {
      c.moveTo(x, y);
      c.lineTo(x + w / 2, y + h);
      c.lineTo(x + w, y);
    }
    c.closePath();
    c.fill();
  }

  /** Filled dot: the travelling phase / playhead marker */
  dot(x: number, y: number, r: number, color: string, alpha = 1): void {
    const c = this.ctx;
    c.fillStyle = alpha < 1 ? withAlpha(color, alpha) : color;
    c.beginPath();
    c.arc(x, y, r, 0, Math.PI * 2);
    c.fill();
  }

  /** Ring filled with the background (pen-dot marker) */
  ring(x: number, y: number, r: number, color: string): void {
    const c = this.ctx;
    c.beginPath();
    c.arc(x, y, r, 0, Math.PI * 2);
    c.fillStyle = theme().bg;
    c.fill();
    c.strokeStyle = color;
    c.lineWidth = metrics.stroke;
    c.stroke();
  }

  /** Line with round caps (only the pen dot's track uses these) */
  roundLine(x1: number, y1: number, x2: number, y2: number, color: string, alpha = 1): void {
    const c = this.ctx;
    c.strokeStyle = alpha < 1 ? withAlpha(color, alpha) : color;
    c.lineWidth = metrics.stroke;
    c.lineCap = "round";
    c.beginPath();
    c.moveTo(x1, y1);
    c.lineTo(x2, y2);
    c.stroke();
    c.lineCap = "butt";
  }

  /** Path through points given as parallel x/y arrays */
  static path(xs: ArrayLike<number>, ys: ArrayLike<number>, close?: { baseline: number }): Path2D {
    const p = new Path2D();
    const n = Math.min(xs.length, ys.length);
    if (n === 0) return p;
    if (close) {
      p.moveTo(xs[0], close.baseline);
      p.lineTo(xs[0], ys[0]);
    } else p.moveTo(xs[0], ys[0]);
    for (let i = 1; i < n; i++) p.lineTo(xs[i], ys[i]);
    if (close) {
      p.lineTo(xs[n - 1], close.baseline);
      p.closePath();
    }
    return p;
  }

  /** Square handle centred on (x, y) */
  handle(x: number, y: number, color: string, size: number = metrics.handle): void {
    this.ctx.fillStyle = color;
    this.ctx.fillRect(x - size / 2, y - size / 2, size, size);
  }
}
