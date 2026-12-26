// Layout helpers. Pages are laid out on the fixed 1600 x 1000 reference grid,
// so a page simply remembers where each control goes.

import { metrics, theme, type Hue } from "../../theme/tokens";
import type { Gfx } from "../core/gfx";
import { Rect, type Pt } from "../core/geom";
import { Node, type PointerInfo } from "../core/node";
import { root } from "../core/root";

/** A group of controls at fixed reference positions */
export class Page extends Node {
  private placed: [Node, Rect][] = [];

  put<T extends Node>(node: T, x: number, y: number, w: number, h: number): T {
    this.add(node);
    this.placed.push([node, new Rect(x, y, w, h)]);
    return node;
  }

  override layout(): void {
    for (const [n, r] of this.placed) n.setRect(r);
  }
}

/** Shows one child at a time */
export class Switcher extends Node {
  constructor(readonly index: () => number) {
    super();
  }

  private sync(): void {
    const i = this.index();
    this.children.forEach((c, k) => (c.visible = k === i));
  }

  override layout(): void {
    for (const c of this.children) c.setRect(this.rect);
  }

  override draw(g: Gfx): void {
    this.sync();
    this.drawChildren(g);
  }

  override hitTest(p: Pt): Node | null {
    this.sync();
    return super.hitTest(p);
  }
}

/** A row of names; the chosen one is drawn in its hue and underlined */
export class TabRow extends Node {
  constructor(
    readonly labels: string[],
    readonly get: () => number,
    readonly set: (i: number) => void,
    readonly hue: (i: number) => Hue,
  ) {
    super();
    this.interactive = true;
    this.cursor = "pointer";
  }

  private slots(g: Gfx): Rect[] {
    let x = this.rect.x;
    return this.labels.map((l) => {
      const w = g.measure(l, "label");
      const r = new Rect(x, this.rect.y, w, this.rect.h);
      x += w + 30;
      return r;
    });
  }

  override draw(g: Gfx): void {
    const sel = this.get();
    this.slots(g).forEach((r, i) => {
      const on = i === sel;
      const color = on ? this.hue(i).base : theme().ink;
      g.text(this.labels[i], r.x, r.y + 20, { size: "label", color, alpha: on ? 1 : metrics.opacity.inactiveText });
      if (on) g.fill(new Rect(r.x, r.y + 27, r.w, metrics.stroke), color);
    });
  }

  override onPointerDown(e: PointerInfo): boolean {
    if (e.button !== 0) return false;
    const i = this.slots(root().g).findIndex((r) => e.x >= r.x - 12 && e.x < r.r + 12);
    if (i >= 0) {
      this.set(i);
      root().invalidate();
    }
    return false;
  }
}
