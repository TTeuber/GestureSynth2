// Tiles: the default control. A rectangle that fills with the value; the text
// inside inverts where the fill crosses it.

import { metrics, theme } from "../../theme/tokens";
import type { Gfx } from "../core/gfx";
import { Rect } from "../core/geom";
import { ParamControl } from "./param-control";

/** Tall tile: fills from the bottom (or from the centre for bipolar ranges) */
export class Tile extends ParamControl {
  constructor(key: string, label?: string) {
    super(key, null, label);
  }

  body(): Rect {
    return this.rect;
  }

  override valueRect(): Rect {
    const b = this.body();
    return new Rect(b.x, b.y + b.h * 0.18, b.w, metrics.type.value + 10);
  }

  drawControl(g: Gfx): void {
    const key = this.yKey!;
    const b = this.body();
    const n = this.norm(key);
    const color = this.fillColor();
    const bipolar = this.isBipolar(key);

    let fill: Rect;
    if (bipolar) {
      const mid = b.cy;
      const top = b.b - n * b.h;
      fill = top < mid ? new Rect(b.x, top, b.w, mid - top) : new Rect(b.x, mid, b.w, top - mid);
      if (fill.h < metrics.stroke) fill = new Rect(b.x, mid - metrics.stroke / 2, b.w, metrics.stroke);
    } else {
      const h = Math.max(metrics.stroke, n * b.h);
      fill = new Rect(b.x, b.b - h, b.w, h);
    }
    g.fill(fill, color);

    const name = this.label || this.store.spec(key).label;
    const valueY = bipolar ? b.b - 12 : b.y + b.h * 0.18 + metrics.type.value;
    const nameY = bipolar ? b.y + metrics.type.label + 8 : b.b - 12;
    g.invertedText(this.text(key), b.cx, valueY, fill, { size: "value", align: "center", alpha: this.hovered || this.isDragging() ? 1 : metrics.opacity.readout });
    g.invertedText(name, b.cx, nameY, fill, { size: "label", align: "center" });
  }
}

/** Wide tile: fills from the left (or centre for bipolar), name left, value right */
export class WideTile extends ParamControl {
  constructor(key: string, label?: string) {
    super(null, key, label);
    this.travel = 260;
  }

  body(): Rect {
    return this.rect;
  }

  override valueRect(): Rect {
    const b = this.body();
    return new Rect(b.cx, b.y, b.w / 2 - 10, b.h);
  }

  drawControl(g: Gfx): void {
    const key = this.xKey!;
    const b = this.body();
    const n = this.norm(key);
    const bipolar = this.isBipolar(key);
    let fill: Rect;
    if (bipolar) {
      const mid = b.cx;
      const x = b.x + n * b.w;
      fill = x > mid ? new Rect(mid, b.y, x - mid, b.h) : new Rect(x, b.y, mid - x, b.h);
      if (fill.w < metrics.stroke) fill = new Rect(mid - metrics.stroke / 2, b.y, metrics.stroke, b.h);
    } else {
      fill = new Rect(b.x, b.y, Math.max(metrics.stroke, n * b.w), b.h);
      if (n < 0.999) g.strokeRect(b, theme().panel.base, metrics.opacity.outline);
    }
    g.fill(fill, this.fillColor());
    const y = b.cy + metrics.type.label * 0.36;
    const name = this.label || this.store.spec(key).label;
    g.invertedText(name, b.x + 12, y, fill, { size: "label" });
    g.invertedText(this.text(key), b.r - 12, y, fill, { size: "value", align: "right", alpha: this.hovered || this.isDragging() ? 1 : metrics.opacity.readout });
  }
}
