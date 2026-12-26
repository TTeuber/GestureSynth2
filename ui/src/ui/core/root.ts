// Owns the canvas: scaling, the redraw loop, pointer/keyboard routing,
// overlays (menus), modulation drag-and-drop and in-place text entry.

import { metrics, theme } from "../../theme/tokens";
import { Gfx } from "./gfx";
import { Rect, type Pt } from "./geom";
import type { Node, PointerInfo } from "./node";

export interface ModDragState {
  source: string;
  p: Pt;
  target: Node | null;
}

interface OverlayEntry {
  node: Node;
  onDismiss?: () => void;
  /** Panels like the preset browser stay open while the rest of the window is used */
  persistent?: boolean;
}

let instance: Root | null = null;

export function root(): Root {
  if (!instance) throw new Error("UI root not created");
  return instance;
}

export class Root {
  readonly g: Gfx;
  scale = 1;
  private offsetX = 0;
  private offsetY = 0;
  private dpr = 1;
  private overlays: OverlayEntry[] = [];
  private capture: Node | null = null;
  private hoverNode: Node | null = null;
  private downAt: Pt = { x: 0, y: 0 };
  private lastAt: Pt = { x: 0, y: 0 };
  private lastDownTime = 0;
  private lastDownNode: Node | null = null;
  private clicks = 0;
  private dirty = true;
  private input: HTMLInputElement | null = null;
  private keyHandlers: ((e: KeyboardEvent) => boolean)[] = [];
  private animators = new Set<() => boolean>();
  modDrag: ModDragState | null = null;
  /** Fired when a source drag ends without hitting a target (a click on the source) */
  onModDragCancelled: ((source: string, moved: boolean) => void) | null = null;

  constructor(
    readonly canvas: HTMLCanvasElement,
    public app: Node,
  ) {
    instance = this;
    const ctx = canvas.getContext("2d", { alpha: false });
    if (!ctx) throw new Error("no 2d context");
    this.g = new Gfx(ctx);

    canvas.style.touchAction = "none";
    canvas.addEventListener("pointerdown", (e) => this.pointerDown(e));
    canvas.addEventListener("pointermove", (e) => this.pointerMove(e));
    canvas.addEventListener("pointerup", (e) => this.pointerUp(e));
    canvas.addEventListener("pointercancel", (e) => this.pointerUp(e));
    canvas.addEventListener("pointerleave", () => this.setHover(null, { x: -1, y: -1 }));
    canvas.addEventListener("contextmenu", (e) => e.preventDefault());
    canvas.addEventListener("wheel", (e) => this.wheel(e), { passive: false });
    window.addEventListener("keydown", (e) => this.keyDown(e));
    new ResizeObserver(() => this.resize()).observe(document.body);
    this.resize();
    requestAnimationFrame(() => this.loop());
  }

  invalidate(): void {
    this.dirty = true;
  }

  /** Run `step` every frame until it returns false */
  animate(step: () => boolean): void {
    this.animators.add(step);
    this.invalidate();
  }

  onKey(handler: (e: KeyboardEvent) => boolean): void {
    this.keyHandlers.push(handler);
  }

  // --- Layout ------------------------------------------------------------------

  private resize(): void {
    const w = window.innerWidth;
    const h = window.innerHeight;
    this.dpr = window.devicePixelRatio || 1;
    this.canvas.style.width = `${w}px`;
    this.canvas.style.height = `${h}px`;
    this.canvas.width = Math.round(w * this.dpr);
    this.canvas.height = Math.round(h * this.dpr);
    this.scale = Math.min(w / metrics.refW, h / metrics.refH);
    this.offsetX = (w - metrics.refW * this.scale) / 2;
    this.offsetY = (h - metrics.refH * this.scale) / 2;
    this.g.pixelScale = this.scale * this.dpr;
    this.app.setRect(new Rect(0, 0, metrics.refW, metrics.refH));
    this.invalidate();
  }

  toRef(clientX: number, clientY: number): Pt {
    return { x: (clientX - this.offsetX) / this.scale, y: (clientY - this.offsetY) / this.scale };
  }

  toCss(r: Rect): { left: number; top: number; width: number; height: number } {
    return { left: this.offsetX + r.x * this.scale, top: this.offsetY + r.y * this.scale, width: r.w * this.scale, height: r.h * this.scale };
  }

  // --- Drawing -----------------------------------------------------------------

  private loop(): void {
    for (const step of [...this.animators]) {
      if (!step()) this.animators.delete(step);
      this.dirty = true;
    }
    if (this.dirty) {
      this.dirty = false;
      this.draw();
    }
    requestAnimationFrame(() => this.loop());
  }

  private draw(): void {
    const c = this.g.ctx;
    const t = theme();
    c.setTransform(1, 0, 0, 1, 0, 0);
    c.fillStyle = t.bg;
    c.fillRect(0, 0, this.canvas.width, this.canvas.height);
    const s = this.scale * this.dpr;
    c.setTransform(s, 0, 0, s, this.offsetX * this.dpr, this.offsetY * this.dpr);
    this.app.draw(this.g);
    for (const o of this.overlays) o.node.draw(this.g);
    if (this.modDrag) this.drawModDrag(this.modDrag);
  }

  private drawModDrag(d: ModDragState): void {
    // The ghost is drawn by whoever owns the drag via this hook
    this.modDragPainter?.(this.g, d);
  }

  modDragPainter: ((g: Gfx, d: ModDragState) => void) | null = null;

  // --- Overlays ------------------------------------------------------------------

  openOverlay(node: Node, onDismiss?: () => void, persistent = false): void {
    this.overlays.push({ node, onDismiss, persistent });
    this.invalidate();
  }

  closeOverlay(node: Node): void {
    this.overlays = this.overlays.filter((o) => o.node !== node);
    this.invalidate();
  }

  closeAllOverlays(): void {
    const list = this.overlays;
    this.overlays = [];
    for (const o of list) o.onDismiss?.();
    this.invalidate();
  }

  private closeTransientOverlays(clickedAt: Pt): void {
    const stays = (o: OverlayEntry) => o.persistent || o.node.rect.contains(clickedAt);
    const closing = this.overlays.filter((o) => !stays(o));
    if (!closing.length) return;
    this.overlays = this.overlays.filter(stays);
    for (const o of closing) o.onDismiss?.();
    this.invalidate();
  }

  hasOverlay(): boolean {
    return this.overlays.length > 0;
  }

  // --- Pointer -----------------------------------------------------------------------

  private info(e: PointerEvent | WheelEvent): PointerInfo {
    const p = this.toRef(e.clientX, e.clientY);
    const info: PointerInfo = {
      x: p.x,
      y: p.y,
      dx: p.x - this.downAt.x,
      dy: p.y - this.downAt.y,
      mx: p.x - this.lastAt.x,
      my: p.y - this.lastAt.y,
      shift: e.shiftKey,
      alt: e.altKey,
      meta: e.metaKey || e.ctrlKey,
      button: e.button,
      clicks: this.clicks,
    };
    return info;
  }

  private hitTest(p: Pt): Node | null {
    for (let i = this.overlays.length - 1; i >= 0; i--) {
      const hit = this.overlays[i].node.hitTest(p);
      if (hit) return hit;
    }
    return this.app.hitTest(p);
  }

  private setHover(node: Node | null, p: Pt): void {
    if (node === this.hoverNode) return;
    if (this.hoverNode) {
      this.hoverNode.hovered = false;
      this.hoverNode.onHover(false, p);
    }
    this.hoverNode = node;
    if (node) {
      node.hovered = true;
      node.onHover(true, p);
    }
    this.canvas.style.cursor = node?.cursor ?? "default";
    this.invalidate();
  }

  private pointerDown(e: PointerEvent): void {
    this.commitTextEdit();
    const p = this.toRef(e.clientX, e.clientY);
    const hit = this.hitTest(p);

    // A click outside an overlay dismisses it (unless it is persistent); the click still reaches what's underneath
    if (this.overlays.length > 0) this.closeTransientOverlays(p);

    const now = performance.now();
    const near = Math.hypot(p.x - this.downAt.x, p.y - this.downAt.y) < 6;
    this.clicks = hit === this.lastDownNode && now - this.lastDownTime < 380 && near ? this.clicks + 1 : 1;
    this.lastDownTime = now;
    this.lastDownNode = hit;
    this.downAt = p;
    this.lastAt = p;

    if (!hit) return;
    const info = this.info(e);
    if (e.button === 2 || (e.button === 0 && e.ctrlKey && navigator.platform.startsWith("Mac"))) {
      hit.onContextMenu(info);
      this.invalidate();
      return;
    }
    const captured = hit.onPointerDown(info);
    if (captured || this.modDrag) {
      if (captured) this.capture = hit;
      this.canvas.setPointerCapture(e.pointerId);
    }
    this.invalidate();
  }

  private pointerMove(e: PointerEvent): void {
    const info = this.info(e);
    this.lastAt = { x: info.x, y: info.y };
    if (this.modDrag) {
      this.modDrag.p = { x: info.x, y: info.y };
      const hit = this.findModTarget(this.modDrag.source, info);
      this.modDrag.target = hit;
      this.canvas.style.cursor = hit ? "copy" : "grabbing";
      this.invalidate();
      return;
    }
    if (this.capture) {
      this.capture.onPointerMove(info);
      this.invalidate();
      return;
    }
    const hit = this.hitTest(info);
    this.setHover(hit, info);
    hit?.onHoverMove(info);
    if (hit) this.invalidate();
  }

  private findModTarget(source: string, p: Pt): Node | null {
    let n = this.app.hitTest(p);
    while (n && !n.acceptsModDrop(source, p)) n = n.parent;
    return n;
  }

  private pointerUp(e: PointerEvent): void {
    const info = this.info(e);
    if (this.modDrag) {
      const d = this.modDrag;
      this.modDrag = null;
      if (d.target) d.target.onModDrop(d.source, info);
      else this.onModDragCancelled?.(d.source, Math.hypot(info.dx, info.dy) > 4);
      this.canvas.style.cursor = "default";
    }
    if (this.capture) {
      const c = this.capture;
      this.capture = null;
      c.onPointerUp(info);
    }
    if (this.canvas.hasPointerCapture(e.pointerId)) this.canvas.releasePointerCapture(e.pointerId);
    this.invalidate();
  }

  private wheel(e: WheelEvent): void {
    e.preventDefault();
    const info = this.info(e);
    this.hitTest(info)?.onWheel(info, e.deltaY * (e.deltaMode === 1 ? 16 : 1));
    this.invalidate();
  }

  /** Begin dragging a modulation source; drop targets are found by hit testing */
  startModDrag(source: string, p: Pt): void {
    this.modDrag = { source, p, target: null };
    this.canvas.style.cursor = "grabbing";
    this.invalidate();
  }

  // --- Keyboard & text entry -------------------------------------------------------------

  private keyDown(e: KeyboardEvent): void {
    if (this.input) return;
    if (e.key === "Escape" && this.overlays.length) {
      this.closeAllOverlays();
      return;
    }
    for (const h of this.keyHandlers)
      if (h(e)) {
        e.preventDefault();
        this.invalidate();
        return;
      }
  }

  isEditingText(): boolean {
    return this.input !== null;
  }

  /** Edit a value in place: an unstyled input floated over the control */
  editText(r: Rect, initial: string, onCommit: (text: string) => void, align: "left" | "center" | "right" = "center"): void {
    this.commitTextEdit();
    const input = document.createElement("input");
    const css = this.toCss(r);
    const t = theme();
    Object.assign(input.style, {
      position: "fixed",
      left: `${css.left}px`,
      top: `${css.top}px`,
      width: `${css.width}px`,
      height: `${css.height}px`,
      font: `${metrics.weight.value} ${metrics.type.value * this.scale}px ${metrics.font}`,
      color: t.accent,
      caretColor: t.accent,
      background: t.bg,
      border: "none",
      outline: "none",
      padding: "0",
      margin: "0",
      textAlign: align,
    } as Partial<CSSStyleDeclaration>);
    input.value = initial;
    let done = false;
    const finish = (commit: boolean) => {
      if (done) return;
      done = true;
      if (commit) onCommit(input.value);
      input.remove();
      this.input = null;
      this.invalidate();
    };
    input.addEventListener("keydown", (e) => {
      e.stopPropagation();
      if (e.key === "Enter") finish(true);
      else if (e.key === "Escape") finish(false);
    });
    input.addEventListener("blur", () => finish(true));
    document.body.appendChild(input);
    this.input = input;
    (input as HTMLInputElement & { __finish?: (c: boolean) => void }).__finish = finish;
    input.focus();
    input.select();
  }

  private commitTextEdit(): void {
    const input = this.input as (HTMLInputElement & { __finish?: (c: boolean) => void }) | null;
    input?.__finish?.(true);
  }
}
