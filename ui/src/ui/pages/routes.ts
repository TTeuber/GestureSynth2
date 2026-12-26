// Routes: every modulation routing in one list. Depth is a centre-out bar in
// the source's hue; drag it sideways. Hovering a row highlights its source.

import { metrics, sourceHue, theme } from "../../theme/tokens";
import type { Gfx } from "../core/gfx";
import { Rect, type Pt } from "../core/geom";
import { Node, type PointerInfo } from "../core/node";
import { root } from "../core/root";
import { Page } from "../panels/layout";
import { ui } from "../state";

const kRowsPerColumn = 14;
const kRowStep = 40;
const kMaxRows = kRowsPerColumn * 2;

class RouteRow extends Node {
  private dragging = false;

  constructor(readonly index: number) {
    super();
    this.interactive = true;
  }

  private routing() {
    return ui.store.mods[this.index];
  }

  override hitTest(p: Pt): Node | null {
    return this.routing() ? super.hitTest(p) : null;
  }

  private parts() {
    const r = this.rect;
    return {
      depth: new Rect(r.x + 280, r.y + 3, r.w - 280 - 200, r.h - 6),
      twoWay: new Rect(r.r - 186, r.y, 84, r.h),
      on: new Rect(r.r - 94, r.y, 56, r.h),
      remove: new Rect(r.r - 28, r.y, 28, r.h),
    };
  }

  override draw(g: Gfx): void {
    const m = this.routing();
    if (!m) return;
    const t = theme();
    const hue = sourceHue(m.src);
    const p = this.parts();
    const r = this.rect;
    const ty = r.cy + 6;
    const srcName = ui.store.sourceSpec(m.src)?.label ?? m.src;
    const dst = ui.store.hasParam(m.dst) ? ui.store.spec(m.dst).name.toLowerCase() : m.dst;

    g.alpha(m.bypass ? metrics.opacity.bypassed : 1, () => {
      g.text(srcName, r.x, ty, { size: "label", color: hue.base });
      g.text(dst, r.x + 72, ty, { size: "label", alpha: this.hovered ? 1 : metrics.opacity.readout });

      const d = p.depth;
      g.fill(d, t.ink, metrics.opacity.track);
      const x = d.cx + m.depth * (d.w / 2);
      const fill = new Rect(Math.min(d.cx, x), d.y, Math.max(metrics.stroke, Math.abs(x - d.cx)), d.h);
      g.fill(fill, this.dragging ? hue.drag : this.hovered ? hue.hover : hue.base);
      const depthText = `${Math.round(m.depth * 100)}`;
      g.invertedText(depthText, m.depth < 0 ? d.r - 8 : d.x + 8, ty, fill, { size: "value", align: m.depth < 0 ? "right" : "left" });
    });

    this.flag(g, p.twoWay, "2-way", m.bipolar, hue.base);
    this.flag(g, p.on, "on", !m.bypass, hue.base);
    const c = p.remove;
    const s = 6;
    g.line(c.cx - s, c.cy - s, c.cx + s, c.cy + s, t.ink, 0.6);
    g.line(c.cx - s, c.cy + s, c.cx + s, c.cy - s, t.ink, 0.6);
  }

  private flag(g: Gfx, r: Rect, label: string, on: boolean, color: string): void {
    const box = new Rect(r.x, r.cy - 8, 16, 16);
    if (on) g.fill(box, color);
    else g.strokeRect(box, color, 0.8);
    g.text(label, box.r + 8, r.cy + 5, { size: "small", alpha: on ? 1 : metrics.opacity.readout });
  }

  override onHover(over: boolean): void {
    const m = this.routing();
    if (over && m) ui.hoverSource = m.src;
    else if (!over) ui.hoverSource = null;
  }

  override onPointerDown(e: PointerInfo): boolean {
    const m = this.routing();
    if (!m || e.button !== 0) return false;
    const p = this.parts();
    if (p.depth.expand(0, 3).contains(e)) {
      if (e.alt || e.meta) {
        ui.store.setModDepth(m.src, m.dst, 0);
        return false;
      }
      this.dragging = true;
      ui.store.beginModGesture();
      return true;
    }
    if (p.twoWay.contains(e)) ui.store.setModFlag(m.src, m.dst, "bipolar", !m.bipolar);
    else if (p.on.contains(e)) ui.store.setModFlag(m.src, m.dst, "bypass", !m.bypass);
    else if (p.remove.contains(e)) {
      ui.hoverSource = null;
      ui.store.removeMod(m.src, m.dst);
    }
    root().invalidate();
    return false;
  }

  override onPointerMove(e: PointerInfo): void {
    const m = this.routing();
    if (!m || !this.dragging) return;
    const d = this.parts().depth;
    ui.store.setModDepth(m.src, m.dst, m.depth + (e.mx / (d.w / 2)) * (e.shift ? 0.15 : 1));
  }

  override onPointerUp(): void {
    if (!this.dragging) return;
    this.dragging = false;
    ui.store.endModGesture();
  }
}

class RoutesHeader extends Node {
  override draw(g: Gfx): void {
    const n = ui.store.mods.length;
    const r = this.rect;
    if (n === 0) {
      g.text("nothing is modulated yet", r.x, r.y + 60, { size: "value" });
      g.text("drag a source from the strip below onto any control. its routing shows up here, and as a rail beside the control.", r.x, r.y + 92, {
        size: "label",
        alpha: metrics.opacity.readout,
      });
      return;
    }
    const more = n > kMaxRows ? ` · ${n - kMaxRows} more not shown` : "";
    g.text(`${n} of 64 routings${more}`, r.x, r.y + 18, { size: "small", alpha: metrics.opacity.readout });
    g.text("drag a bar to change depth · alt-click a bar for zero", r.r, r.y + 18, { size: "small", align: "right", alpha: metrics.opacity.inactiveText });
  }
}

export function routesPage(): Page {
  const p = new Page();
  p.put(new RoutesHeader(), 40, 84, 1520, 30);
  for (let i = 0; i < kMaxRows; i++) {
    const col = Math.floor(i / kRowsPerColumn);
    const row = i % kRowsPerColumn;
    p.put(new RouteRow(i), 40 + col * 780, 124 + row * kRowStep, 740, 32);
  }
  return p;
}
