// Phase 1 scaffold page: proves the bridge end to end (values, gestures,
// modulation drag-and-drop, telemetry). Replaced by the real panel in phase 5.

import { metrics, sourceHue, theme } from "../theme/tokens";
import type { Gfx } from "./core/gfx";
import { Rect } from "./core/geom";
import { Node } from "./core/node";
import { root } from "./core/root";
import { SourceChip } from "./controls/source-chip";
import { Tile, WideTile } from "./controls/tile";
import { ui } from "./state";

export class App extends Node {
  private tiles: Node[] = [];
  private chips: SourceChip[] = [];
  private built = false;

  build(): void {
    if (this.built || !ui.store.ready) return;
    this.built = true;
    for (const key of ["oscLevel", "subLevel", "noiseLevel", "reso", "drive", "oscPw", "glide", "master"]) this.tiles.push(this.add(new Tile(key)));
    for (const key of ["cutoff", "oscTune", "pan"]) this.tiles.push(this.add(new WideTile(key)));
    for (const s of ui.store.sources)
      this.chips.push(
        this.add(
          new SourceChip(s.key, s.label, () => {
            ui.selectedSource = ui.selectedSource === s.key ? null : s.key;
            root().invalidate();
          }),
        ),
      );
    root().modDragPainter = (g, d) => {
      const hue = sourceHue(d.source);
      g.fill(new Rect(d.p.x - 6, d.p.y - 6, 12, 12), hue.base);
      g.text(d.source, d.p.x + 12, d.p.y + 5, { size: "small", color: hue.lite });
    };
    this.layout();
  }

  override layout(): void {
    const g = metrics.gutter;
    let x = g;
    const tileW = 96;
    for (const t of this.tiles.slice(0, 8)) {
      t.setRect(new Rect(x, 120, tileW, 200));
      x += tileW + 40;
    }
    this.tiles.slice(8).forEach((t, i) => t.setRect(new Rect(g + i * 380, 380, 340, 44)));
    this.chips.forEach((c, i) => c.setRect(new Rect(g + (i % 10) * 150, 500 + Math.floor(i / 10) * 44, 130, 34)));
  }

  override draw(gx: Gfx): void {
    const t = theme();
    gx.fill(new Rect(0, 0, metrics.refW, metrics.topBand), t.surface);
    gx.text("gesture synth 2", metrics.gutter, 38, { size: "title" });
    const status = ui.store.ready ? `${ui.store.backend.isMock ? "browser preview" : "plugin"} · ${ui.store.specs.length} parameters` : "connecting…";
    gx.text(status, metrics.refW - metrics.gutter, 38, { size: "small", align: "right", alpha: 0.6 });
    if (!ui.store.ready) return;

    const f = ui.store.frame;
    if (f) {
      const scope = f.scope();
      const r = new Rect(metrics.gutter, 640, metrics.refW - 2 * metrics.gutter, 300);
      const p = new Path2D();
      for (let i = 0; i < scope.length; i++) {
        const x = r.x + (i / (scope.length - 1)) * r.w;
        const y = r.cy - scope[i] * r.h * 0.5;
        if (i === 0) p.moveTo(x, y);
        else p.lineTo(x, y);
      }
      gx.glow(t.panel.base, () => gx.strokePath(p, t.panel.base));
      gx.text(`voices ${f.activeVoices}`, r.x, r.b + 24, { size: "small", alpha: 0.6 });
    }
    this.drawChildren(gx);
  }
}
