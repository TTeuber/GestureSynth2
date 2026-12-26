// Small overlay menu (right-click menus, value lists). Sits on the overlay
// tint with no border or shadow; the current item is underlined.

import { metrics, theme } from "../../theme/tokens";
import type { Gfx } from "../core/gfx";
import { Rect, type Pt } from "../core/geom";
import { Node, type PointerInfo } from "../core/node";
import { root } from "../core/root";

export interface MenuItem {
  label: string;
  action?: () => void;
  /** Shown in this colour (e.g. a source's hue) */
  color?: string;
  checked?: boolean;
  disabled?: boolean;
  /** A gap before this item */
  gap?: boolean;
}

const kItemH = 30;
const kPad = 12;

export class Menu extends Node {
  private hoverIndex = -1;

  constructor(private readonly items: MenuItem[]) {
    super();
    this.interactive = true;
  }

  static open(items: MenuItem[], at: Pt): Menu {
    const m = new Menu(items);
    const g = root().g;
    const w = Math.max(160, ...items.map((i) => g.measure(i.label, "label"))) + kPad * 3;
    const h = items.reduce((acc, i) => acc + kItemH + (i.gap ? 10 : 0), 0) + kPad;
    const x = Math.min(at.x, metrics.refW - w - 8);
    const y = Math.min(at.y, metrics.refH - h - 8);
    m.setRect(new Rect(x, y, w, h));
    root().openOverlay(m);
    return m;
  }

  private itemRects(): Rect[] {
    let y = this.rect.y + kPad / 2;
    return this.items.map((i) => {
      if (i.gap) y += 10;
      const r = new Rect(this.rect.x, y, this.rect.w, kItemH);
      y += kItemH;
      return r;
    });
  }

  override draw(g: Gfx): void {
    const t = theme();
    g.fill(this.rect, t.overlay);
    this.itemRects().forEach((r, i) => {
      const item = this.items[i];
      const hot = i === this.hoverIndex && !item.disabled;
      const alpha = item.disabled ? 0.35 : hot ? 1 : metrics.opacity.readout;
      const color = item.color ?? t.ink;
      g.text(item.label, r.x + kPad, r.cy + 6, { size: "label", color, alpha });
      if (item.checked || hot) g.fill(new Rect(r.x + kPad, r.cy + 10, g.measure(item.label, "label"), metrics.stroke), color, item.checked ? 1 : 0.5);
    });
  }

  override onHoverMove(p: Pt): void {
    const i = this.itemRects().findIndex((r) => r.contains(p));
    if (i !== this.hoverIndex) {
      this.hoverIndex = i;
      root().invalidate();
    }
  }

  override onHover(over: boolean): void {
    if (!over) this.hoverIndex = -1;
  }

  override onPointerDown(e: PointerInfo): boolean {
    const i = this.itemRects().findIndex((r) => r.contains(e));
    const item = this.items[i];
    if (!item || item.disabled) return false;
    root().closeOverlay(this);
    item.action?.();
    return false;
  }
}
