// A modulation source handle: drag it onto any control to route it; click it
// to select it (routing view: everything it doesn't touch dims, and dragging a
// control edits this source's depth).

import { metrics, sourceHue, theme } from "../../theme/tokens";
import type { Gfx } from "../core/gfx";
import { Rect } from "../core/geom";
import { Node, type PointerInfo } from "../core/node";
import { root } from "../core/root";
import { ui } from "../state";

export class SourceChip extends Node {
  constructor(
    readonly source: string,
    public label: string,
    /** Called when the chip is clicked (not dragged) */
    public onClick?: () => void,
  ) {
    super();
    this.interactive = true;
    this.cursor = "grab";
  }

  override draw(g: Gfx): void {
    const r = this.rect;
    const hue = sourceHue(this.source);
    const selected = ui.selectedSource === this.source;
    const editing = ui.editorSource === this.source;
    const used = ui.store.routingsFrom(this.source).length > 0;

    // A filled square = this source is routed somewhere; outline = unused
    const sq = Math.round(r.h * 0.4);
    const sx = r.x + 4;
    const sy = r.cy - sq / 2 - 2;
    const square = new Rect(sx, sy, sq, sq);
    if (used) g.fill(square, this.hovered ? hue.hover : hue.base);
    else g.strokeRect(square, hue.base, 1);

    // Live activity: a thin bar showing the source's current value
    const v = ui.store.sourceValue(this.source);
    const bip = ui.store.sourceSpec(this.source)?.bipolar ?? false;
    const bx = sx + sq + 8;
    const barW = Math.max(10, r.r - bx - 4);
    const by = r.b - 3;
    g.fill(new Rect(bx, by, barW, 2), theme().ink, metrics.opacity.track);
    if (bip) {
      const mid = bx + barW / 2;
      const x = mid + (Math.max(-1, Math.min(1, v)) * barW) / 2;
      g.fill(new Rect(Math.min(mid, x), by, Math.abs(x - mid) + 1, 2), hue.base);
    } else g.fill(new Rect(bx, by, Math.max(1, Math.min(1, v) * barW), 2), hue.base);

    const active = selected || editing;
    g.text(this.label, bx, sy + sq - 1, {
      size: "label",
      color: active ? hue.lite : theme().ink,
      alpha: active || this.hovered ? 1 : metrics.opacity.readout,
    });
    if (selected) g.fill(new Rect(bx, sy + sq + 4, g.measure(this.label, "label"), metrics.stroke), hue.base);
  }

  override onHover(over: boolean): void {
    if (over) ui.hoverSource = this.source;
    else if (ui.hoverSource === this.source) ui.hoverSource = null;
  }

  override onPointerDown(e: PointerInfo): boolean {
    if (e.button !== 0) return false;
    root().startModDrag(this.source, e);
    root().onModDragCancelled = (source, moved) => {
      if (source === this.source && !moved) this.onClick?.();
    };
    return false;
  }
}
