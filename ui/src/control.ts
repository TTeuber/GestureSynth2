import { clamp, format, type Hue, parse, toNorm } from './maths';
import { openControlMenu } from './menus';
import type { Rails } from './rails';
import { begin, change, commit, end, findRoute, info, norm, on, onParam, reset, set, setDepth, state } from './state';
import { attr, h, toUnits } from './svg';

export interface Box {
  x: number;
  y: number;
  w: number;
  h: number;
}

export interface ControlOptions {
  param: string;
  /** Use another parameter while a switch is on: a rate that becomes a division when synced. */
  swap?: { when: string; to: string };
  hue: Hue;
  /** Shown instead of the parameter's own label. */
  label?: string;
  /** Greyed out unless this returns true. */
  enabled?: { by: string[]; when: () => boolean };
}

/** Something a source can be dropped on. */
export interface Target {
  readonly param: string;
  readonly el: SVGGElement;
  readonly box: Box;
  highlight(on: boolean): void;
  /** True if it shows the depth itself while highlighted. */
  readonly showsDepth?: boolean;
}

const targets = new Set<Target>();
export const addTarget = (t: Target) => void targets.add(t);

/** The visible target at a point, if any. */
export function targetAt(x: number, y: number): Target | null {
  for (const t of targets) {
    const b = t.box;
    if (x < b.x || x > b.x + b.w || y < b.y || y > b.y + b.h) continue;
    if (info(t.param).mod && t.el.getClientRects().length) return t;
  }
  return null;
}

export const kDepthTravel = 260; // units of drag for the full depth
export const kFine = 0.25;

/**
 * What every control shares: dragging, wheel, typing a value, keyboard, focus, and
 * the two meanings of a drag. Normally it sets the value; while a source is armed it
 * sets how far that source moves the value.
 */
export abstract class Control implements Target {
  readonly el: SVGGElement;
  readonly showsDepth = true;
  protected rails?: Rails;
  protected typed: string | null = null;
  private readonly hit: SVGRectElement;
  private readonly focusLine: SVGRectElement;

  constructor(
    parent: Element,
    protected readonly options: ControlOptions,
    readonly box: Box,
    private readonly axis: 'x' | 'y',
    private readonly travel: number,
    canModulate: boolean,
    focusGap = 12,
  ) {
    this.el = h('g', { class: `ctl hue-${options.hue}`, tabindex: 0, role: 'slider' }, parent);
    const pad = { x: Math.max(0, (40 - box.w) / 2), y: Math.max(0, (40 - box.h) / 2) };
    this.hit = h('rect', { class: 'hit', x: box.x - pad.x, y: box.y - pad.y, width: box.w + 2 * pad.x, height: box.h + 2 * pad.y }, this.el);
    this.focusLine = h('rect', { class: 'focus', x: box.x, y: box.y + box.h + focusGap, width: box.w, height: 3 }, this.el);

    this.hit.addEventListener('pointerdown', (e) => this.press(e));
    this.hit.addEventListener('dblclick', () => this.doubleClick());
    this.hit.addEventListener('wheel', (e) => this.wheel(e), { passive: false });
    this.hit.addEventListener('contextmenu', (e) => {
      e.preventDefault();
      openControlMenu(this.param, options.hue, box);
    });
    this.el.addEventListener('keydown', (e) => this.key(e));
    this.el.addEventListener('blur', () => this.stopTyping(false));

    if (canModulate && info(options.param).mod) addTarget(this);
  }

  /** Subclasses call this once their parts exist. */
  protected start(): void {
    this.el.append(this.focusLine, this.hit); // hit area on top of everything
    const { param, swap, enabled } = this.options;
    const redraw = () => this.refresh();
    onParam(swap ? [param, swap.when, swap.to] : param, redraw);
    if (enabled) onParam(enabled.by, redraw);
    on('armed', redraw);
    if (this.rails) {
      // Only the open page needs to move.
      const page = (this.el.closest('[data-page]') as SVGElement | null)?.dataset.page;
      const animate = () => state.page === page && this.rails!.animate();
      on('routes', redraw);
      on('meters', animate);
      on('page', animate);
    }
    this.refresh();
  }

  get param(): string {
    const { param, swap } = this.options;
    return swap && norm(swap.when) >= 0.5 ? swap.to : param;
  }
  protected get label(): string {
    return this.options.label ?? info(this.param).label;
  }

  /** The text to show: what is being typed, the depth being set, or the value. */
  protected get readout(): string {
    if (this.typed !== null) return this.typed;
    const route = this.depthRoute();
    if (route && this.el.classList.contains('depth')) return String(Math.round(route.depth * 100));
    return format(info(this.param), norm(this.param));
  }

  highlight(isOn: boolean): void {
    this.el.classList.toggle('target', isOn);
    this.el.classList.toggle('depth', isOn);
    this.refresh();
  }

  protected refresh(): void {
    const p = info(this.param);
    const list = this.el.classList;
    list.toggle('untouched', !!state.armed && state.page !== 'mod' && !findRoute(state.armed, this.param));
    list.toggle('offers', !!state.armed && !!p.mod && !!this.rails);
    list.toggle('bypassed', !!this.options.enabled && !this.options.enabled.when());
    attr(this.el, { 'aria-label': p.name, 'aria-valuetext': format(p, norm(this.param)), 'aria-valuenow': Math.round(norm(this.param) * 100), 'aria-valuemin': 0, 'aria-valuemax': 100 });
    this.draw(norm(this.param));
    this.rails?.update();
  }

  protected abstract draw(n: number): void;

  private depthRoute() {
    return state.armed ? findRoute(state.armed, this.param) : undefined;
  }
  private get editsDepth(): boolean {
    return !!state.armed && !!this.rails && !!info(this.param).mod;
  }

  //----------------------------------------------------------------------------

  private press(e: PointerEvent): void {
    if (e.button !== 0) return;
    this.stopTyping(true);
    this.el.focus({ preventScroll: true });
    this.hit.setPointerCapture(e.pointerId);
    const id = this.param;
    const depth = this.editsDepth ? state.armed : null;
    let raw = depth ? (this.depthRoute()?.depth ?? 0) : norm(id);
    let [lastX, lastY] = toUnits(e);
    let moved = false;

    const move = (m: PointerEvent) => {
      const [x, y] = toUnits(m);
      const delta = (this.axis === 'y' || depth ? lastY - y : 0) + (this.axis === 'x' && !depth ? x - lastX : 0);
      const fine = m.shiftKey ? kFine : 1;
      lastX = x;
      lastY = y;
      if (!delta) return;
      if (!moved) {
        moved = true;
        this.el.classList.add('dragging');
        if (depth) this.el.classList.add('depth');
        else begin(id);
      }
      raw += (delta * fine) / (depth ? kDepthTravel : this.travel);
      if (depth) {
        raw = clamp(raw, -1, 1);
        setDepth(depth, id, raw);
      } else {
        // Stop at the ends, so turning back responds at once.
        raw = clamp(raw);
        set(id, raw);
      }
    };
    const up = () => {
      this.hit.removeEventListener('pointermove', move);
      this.hit.removeEventListener('pointerup', up);
      this.hit.removeEventListener('pointercancel', up);
      this.el.classList.remove('dragging', 'depth');
      if (moved) depth ? commit() : end(id);
      else this.tap();
      this.refresh();
    };
    this.hit.addEventListener('pointermove', move);
    this.hit.addEventListener('pointerup', up);
    this.hit.addEventListener('pointercancel', up);
  }

  /** A click that did not become a drag. */
  protected tap(): void {}

  private doubleClick(): void {
    if (this.editsDepth) {
      setDepth(state.armed!, this.param, null);
      commit();
    } else {
      reset(this.param);
    }
  }

  private wheel(e: WheelEvent): void {
    e.preventDefault();
    this.nudge((-(e.deltaY || e.deltaX) / 1500) * (e.shiftKey ? kFine : 1));
  }

  private wheelRest = 0;
  protected nudge(amount: number): void {
    const p = info(this.param);
    const steps = p.kind === 'integer' || p.kind === 'choice' ? p.max - p.min : 0;
    if (steps) {
      // Let small movements add up until they amount to a whole step.
      this.wheelRest += amount;
      const whole = Math.trunc(this.wheelRest * steps);
      if (!whole) return;
      this.wheelRest -= whole / steps;
      amount = whole / steps;
    }
    if (this.editsDepth) {
      setDepth(state.armed!, this.param, (this.depthRoute()?.depth ?? 0) + amount);
      commit();
    } else {
      change(this.param, norm(this.param) + amount);
    }
  }

  private key(e: KeyboardEvent): void {
    if (e.metaKey || e.ctrlKey) return;
    const p = info(this.param);
    const discrete = p.kind === 'integer' || p.kind === 'choice' || p.kind === 'toggle';
    const step = discrete ? 1 / (p.max - p.min) : e.shiftKey ? 0.002 : 0.01;
    const n = norm(this.param);

    if (this.typed !== null) {
      if (e.key === 'Enter') this.stopTyping(true);
      else if (e.key === 'Escape') this.stopTyping(false);
      else if (e.key === 'Backspace') this.typed = this.typed.slice(0, -1);
      else if (e.key.length === 1 && this.typed.length < 7) this.typed += e.key.toLowerCase();
      else return;
      this.refresh();
    } else if (/^[0-9.\-]$/.test(e.key) && p.kind !== 'toggle') {
      this.typed = e.key;
      this.el.classList.add('typing');
      this.refresh();
    } else if (e.key === 'ArrowUp' || e.key === 'ArrowRight') change(this.param, n + step);
    else if (e.key === 'ArrowDown' || e.key === 'ArrowLeft') change(this.param, n - step);
    else if (e.key === 'Home') change(this.param, 0);
    else if (e.key === 'End') change(this.param, 1);
    else if (e.key === 'Backspace' || e.key === 'Delete') this.doubleClick();
    else return;
    e.preventDefault();
    e.stopPropagation();
  }

  private stopTyping(keep: boolean): void {
    if (this.typed === null) return;
    const n = keep ? parse(info(this.param), this.typed) : null;
    this.typed = null;
    this.el.classList.remove('typing');
    if (n !== null) change(this.param, n);
    this.refresh();
  }
}

export const defaultNorm = (id: string) => toNorm(info(id), info(id).def);
