// The preset browser: every preset in one view, a column per category. It
// covers the pages but not the strip, so the keyboard stays in reach.
//
//   click          load (the browser stays open, to audition)
//   double-click   load and close
//   right-click    delete (your own presets)

import type { PresetInfo } from "../../model/types";
import { metrics, theme } from "../../theme/tokens";
import type { Gfx } from "../core/gfx";
import { Rect, type Pt } from "../core/geom";
import { Node, type PointerInfo } from "../core/node";
import { root } from "../core/root";
import { Menu } from "../controls/menu";
import { ui } from "../state";

const kHeaderY = 44;
const kFirstItemY = 74;
const kItemStep = 34;

interface Item {
  info: PresetInfo;
  rect: Rect;
}

interface Action {
  label: string;
  rect: Rect;
  run: () => void;
}

export class PresetBrowser extends Node {
  private static instance: PresetBrowser | null = null;
  private hoverItem: PresetInfo | null = null;
  private hoverAction = -1;

  static isOpen(): boolean {
    return PresetBrowser.instance !== null;
  }

  static toggle(): void {
    if (PresetBrowser.instance) {
      PresetBrowser.close();
      return;
    }
    const b = new PresetBrowser();
    b.interactive = true;
    b.cursor = "pointer";
    b.setRect(new Rect(0, metrics.topBand, metrics.refW, 660));
    PresetBrowser.instance = b;
    root().openOverlay(b, () => (PresetBrowser.instance = null), true);
  }

  static close(): void {
    const b = PresetBrowser.instance;
    PresetBrowser.instance = null;
    if (b) root().closeOverlay(b);
  }

  private columns(): { category: string; items: PresetInfo[] }[] {
    const cols: { category: string; items: PresetInfo[] }[] = [];
    for (const p of ui.store.presets) {
      let col = cols.find((c) => c.category === p.category);
      if (!col) cols.push((col = { category: p.category, items: [] }));
      col.items.push(p);
    }
    if (!cols.some((c) => c.category === "user")) cols.push({ category: "user", items: [] });
    return cols;
  }

  private columnWidth(n: number): number {
    return (metrics.refW - 2 * metrics.gutter) / Math.max(1, n);
  }

  private items(): Item[] {
    const cols = this.columns();
    const w = this.columnWidth(cols.length);
    const out: Item[] = [];
    cols.forEach((c, ci) =>
      c.items.forEach((info, i) => out.push({ info, rect: new Rect(metrics.gutter + ci * w, this.rect.y + kFirstItemY + i * kItemStep, w - 16, kItemStep - 4) })),
    );
    return out;
  }

  private actions(g: Gfx): Action[] {
    const list: { label: string; run: () => void }[] = [
      { label: "save as new preset", run: () => this.save() },
      { label: "init", run: () => ui.store.initPreset() },
    ];
    if (!ui.store.backend.isMock) list.push({ label: "open preset folder", run: () => ui.store.revealPresets() });
    list.push({ label: "close", run: () => PresetBrowser.close() });
    let x = metrics.gutter;
    const y = this.rect.b - 52;
    return list.map((a) => {
      const w = g.measure(a.label, "label");
      const r = new Rect(x, y, w, 34);
      x += w + 40;
      return { ...a, rect: r };
    });
  }

  private save(): void {
    const cur = ui.store.currentPreset;
    const initial = cur.id.startsWith("user/") ? cur.name : "";
    const a = this.actions(root().g)[0];
    root().editText(new Rect(a.rect.x, a.rect.y, 420, a.rect.h), initial, (text) => ui.store.savePreset(text), "left");
  }

  override draw(g: Gfx): void {
    const t = theme();
    const r = this.rect;
    g.fill(r, t.overlay);

    const cols = this.columns();
    const w = this.columnWidth(cols.length);
    cols.forEach((c, i) => {
      const x = metrics.gutter + i * w;
      g.text(c.category, x, r.y + kHeaderY, { size: "small", alpha: metrics.opacity.inactiveText });
      if (c.category === "user" && c.items.length === 0)
        g.text("save a sound", x, r.y + kFirstItemY + 20, { size: "small", alpha: metrics.opacity.inactiveText });
    });

    const current = ui.store.currentPreset.id;
    for (const { info, rect } of this.items()) {
      const on = info.id === current;
      const hot = this.hoverItem?.id === info.id;
      const name = info.name.toLowerCase();
      const y = rect.cy + 6;
      g.text(name, rect.x, y, { size: "label", alpha: on || hot ? 1 : metrics.opacity.readout });
      if (on) g.fill(new Rect(rect.x, y + 6, g.measure(name, "label"), metrics.stroke), t.panel.base);
    }

    this.actions(g).forEach((a, i) => {
      const hot = i === this.hoverAction;
      g.text(a.label, a.rect.x, a.rect.cy + 6, { size: "label", alpha: hot ? 1 : metrics.opacity.readout });
      if (hot) g.fill(new Rect(a.rect.x, a.rect.cy + 12, a.rect.w, metrics.stroke), t.ink, 0.5);
    });
    g.text("click to load · double-click to load and close · right-click your own to delete", r.r - metrics.gutter, r.b - 30, {
      size: "small",
      align: "right",
      alpha: metrics.opacity.inactiveText,
    });
  }

  private itemAt(p: Pt): PresetInfo | null {
    return this.items().find((i) => i.rect.contains(p))?.info ?? null;
  }

  override onHoverMove(p: Pt): void {
    const item = this.itemAt(p);
    const action = this.actions(root().g).findIndex((a) => a.rect.expand(6).contains(p));
    if (item?.id !== this.hoverItem?.id || action !== this.hoverAction) {
      this.hoverItem = item;
      this.hoverAction = action;
      root().invalidate();
    }
  }

  override onHover(over: boolean): void {
    if (!over) {
      this.hoverItem = null;
      this.hoverAction = -1;
    }
  }

  override onPointerDown(e: PointerInfo): boolean {
    if (e.button !== 0) return false;
    const item = this.itemAt(e);
    if (item) {
      if (item.id !== ui.store.currentPreset.id || ui.store.presetModified) ui.store.loadPreset(item.id);
      if (e.clicks >= 2) PresetBrowser.close();
      return false;
    }
    this.actions(root().g)
      .find((a) => a.rect.expand(6).contains(e))
      ?.run();
    return false;
  }

  override onContextMenu(e: PointerInfo): void {
    const item = this.itemAt(e);
    if (!item || item.factory) return;
    Menu.open([{ label: `delete ${item.name.toLowerCase()}`, action: () => ui.store.deletePreset(item.id) }], e);
  }
}
