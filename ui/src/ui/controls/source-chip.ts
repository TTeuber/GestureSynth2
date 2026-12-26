// A modulation source: a small live picture of the source in its hue.
//   drag it onto any control   route it there
//   click                      routing view: what it doesn't touch dims, and
//                              dragging a control sets this source's depth
//   double-click (env / lfo)   open it in the mod page editor

import { metrics, sourceHue, theme } from "../../theme/tokens";
import { Gfx } from "../core/gfx";
import { Rect } from "../core/geom";
import { Node, type PointerInfo } from "../core/node";
import { root } from "../core/root";
import { ui } from "../state";
import { drawMiniEnv } from "./env-view";
import { lfoValueAt } from "./lfo-view";

export class SourceChip extends Node {
  private downClicks = 1;

  constructor(
    readonly source: string,
    public label: string,
    /** Double-click action (open the editor) */
    public onOpen?: () => void,
  ) {
    super();
    this.interactive = true;
    this.cursor = "grab";
  }

  private display(): Rect {
    return new Rect(this.rect.x, this.rect.y + 24, this.rect.w, this.rect.h - 34);
  }

  override draw(g: Gfx): void {
    const r = this.rect;
    const hue = sourceHue(this.source);
    const selected = ui.selectedSource === this.source;
    const used = ui.store.routingsFrom(this.source).length > 0;
    const focus = ui.focusSource();
    const dim = focus !== null && focus !== this.source;
    const color = this.hovered ? hue.hover : hue.base;

    g.alpha(dim ? 0.55 : 1, () => {
      // Pin: filled when the source is routed somewhere
      const pin = new Rect(r.x, r.y + 6, 10, 10);
      if (used) g.fill(pin, color);
      else g.strokeRect(pin, color, 0.6);
      g.text(this.label, r.x + 16, r.y + 16, { size: "small", color: selected ? hue.lite : theme().ink, alpha: selected || this.hovered ? 1 : metrics.opacity.readout });

      const d = this.display();
      if (this.source.startsWith("env")) drawMiniEnv(g, d, Number(this.source[3]) - 1, color);
      else if (this.source.startsWith("lfo")) this.drawMiniLfo(g, d, Number(this.source[3]) - 1, color);
      else this.drawMeter(g, d, color);

      if (selected) g.fill(new Rect(r.x, r.b - 3, r.w, metrics.stroke), hue.base);
    });
  }

  private drawMiniLfo(g: Gfx, b: Rect, lfo: number, color: string): void {
    const n = 48;
    const xs = new Float32Array(n);
    const ys = new Float32Array(n);
    for (let i = 0; i < n; i++) {
      const t = i / (n - 1);
      xs[i] = b.x + t * b.w;
      ys[i] = b.cy - lfoValueAt(lfo, Math.min(t, 0.9999)) * (b.h / 2 - 2);
    }
    g.strokePath(Gfx.path(xs, ys), color);
    const v = ui.store.sourceValue(this.source);
    const f = ui.store.frame;
    const phase = f ? f.lfoPhase(lfo) % 1 : 0;
    g.dot(b.x + phase * b.w, b.cy - v * (b.h / 2 - 2), 4, color);
  }

  private drawMeter(g: Gfx, b: Rect, color: string): void {
    const v = ui.store.sourceValue(this.source);
    const bip = ui.store.sourceSpec(this.source)?.bipolar ?? false;
    const y = b.cy - 4;
    const bar = new Rect(b.x, y, b.w, 8);
    g.fill(bar, theme().ink, metrics.opacity.track);
    if (bip) {
      const x = bar.cx + (Math.max(-1, Math.min(1, v)) * bar.w) / 2;
      g.fill(new Rect(Math.min(bar.cx, x), y, Math.max(metrics.stroke, Math.abs(x - bar.cx)), 8), color);
    } else g.fill(new Rect(bar.x, y, Math.max(metrics.stroke, Math.max(0, Math.min(1, v)) * bar.w), 8), color);
  }

  override onHover(over: boolean): void {
    if (over) ui.hoverSource = this.source;
    else if (ui.hoverSource === this.source) ui.hoverSource = null;
  }

  override onPointerDown(e: PointerInfo): boolean {
    if (e.button !== 0) return false;
    this.downClicks = e.clicks;
    root().startModDrag(this.source, e);
    root().onModDragCancelled = (source, moved) => {
      if (source !== this.source || moved) return;
      if (this.downClicks >= 2 && this.onOpen) {
        ui.selectedSource = null;
        this.onOpen();
      } else ui.selectedSource = ui.selectedSource === this.source ? null : this.source;
      root().invalidate();
    };
    return false;
  }
}
