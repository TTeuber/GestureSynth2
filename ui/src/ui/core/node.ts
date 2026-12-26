import type { Gfx } from "./gfx";
import { Rect, type Pt } from "./geom";

export interface PointerInfo extends Pt {
  /** Movement since the pointer went down, in reference units */
  dx: number;
  dy: number;
  /** Movement since the previous event */
  mx: number;
  my: number;
  shift: boolean;
  alt: boolean;
  meta: boolean; // cmd on mac, ctrl elsewhere
  button: number;
  clicks: number;
}

/** A retained UI element positioned in reference units */
export class Node {
  rect = new Rect();
  children: Node[] = [];
  parent: Node | null = null;
  visible = true;
  /** Receives pointer events */
  interactive = false;
  hovered = false;
  cursor = "default";

  add<T extends Node>(child: T): T {
    child.parent = this;
    this.children.push(child);
    return child;
  }

  remove(child: Node): void {
    this.children = this.children.filter((c) => c !== child);
    child.parent = null;
  }

  setRect(r: Rect): this {
    this.rect = r;
    this.layout();
    return this;
  }

  /** Position children inside this.rect */
  layout(): void {}

  draw(g: Gfx): void {
    this.drawChildren(g);
  }

  drawChildren(g: Gfx): void {
    for (const c of this.children) if (c.visible) c.draw(g);
  }

  /** Area that receives pointer events (may be larger than the drawn rect) */
  hitRect(): Rect {
    return this.rect;
  }

  hitTest(p: Pt): Node | null {
    if (!this.visible) return null;
    for (let i = this.children.length - 1; i >= 0; i--) {
      const hit = this.children[i].hitTest(p);
      if (hit) return hit;
    }
    return this.interactive && this.hitRect().contains(p) ? this : null;
  }

  /** Return true to capture the pointer until it is released */
  onPointerDown(_e: PointerInfo): boolean {
    return false;
  }
  onPointerMove(_e: PointerInfo): void {}
  onPointerUp(_e: PointerInfo): void {}
  onHover(_over: boolean, _e: Pt): void {}
  onHoverMove(_e: Pt): void {}
  onWheel(_e: PointerInfo, _deltaY: number): void {}
  onContextMenu(_e: PointerInfo): void {}

  /** Modulation drag-and-drop */
  acceptsModDrop(_source: string, _p: Pt): boolean {
    return false;
  }
  onModDrop(_source: string, _p: Pt): void {}
  /** The parameter a source dropped at p would modulate (shown while dragging) */
  modDropKey(_p: Pt): string | null {
    return null;
  }
}
