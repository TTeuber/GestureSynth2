import { clamp, routeOffset, routeRange, sourceIndex, sources, type Hue, type Route } from './maths';
import { info, norm, state } from './state';
import { attr, h, sector } from './svg';

// Rails show what is moving a control: one per route, outside the control, in the
// colour of the source. The control's own fill never moves.

/** Gives the path covering a..b (0..1) of the k-th rail. */
export type RailPath = (k: number, a: number, b: number) => string;

const rect = (x: number, y: number, w: number, hh: number) => `M${x},${y}h${w}v${hh}h${-w}Z`;

export const besideTile = (x: number, y: number, w: number, hh: number): RailPath => (k, a, b) =>
  rect(x + w + 12 + k * 8, y + hh * (1 - b), 6, hh * (b - a));
export const belowTile = (x: number, y: number, w: number, hh: number): RailPath => (k, a, b) => rect(x + w * a, y + hh + 12 + k * 8, w * (b - a), 6);
export const aroundArc = (cx: number, cy: number): RailPath => (k, a, b) => sector(cx, cy, 76 + k * 8, 70 + k * 8, -135 + 270 * a, -135 + 270 * b);

interface Rail {
  group: SVGGElement;
  track: SVGPathElement;
  range: SVGPathElement;
  notch: SVGPathElement;
}

export class Rails {
  private readonly rails: Rail[] = [];
  private shown: Route[] = [];
  private readonly offer: SVGPathElement;
  private readonly group: SVGGElement;

  constructor(
    parent: SVGGElement,
    private readonly param: () => string,
    private readonly path: RailPath,
    private readonly notchSize: number, // the notch's length as a fraction of the rail
  ) {
    this.group = h('g', { class: 'inert' }, parent);
    this.offer = h('path', { class: 'offer hidden' }, this.group);
  }

  /** Call when routes, base values or the armed source change. */
  update(): void {
    const id = this.param();
    this.shown = state.routes.filter((r) => r.to === id);
    while (this.rails.length < this.shown.length) {
      const group = h('g', {}, this.group);
      this.rails.push({ group, track: h('path', { class: 'track' }, group), range: h('path', { class: 'range' }, group), notch: h('path', { class: 'notch' }, group) });
    }
    const p = info(id);
    const base = norm(id);
    this.rails.forEach((rail, k) => {
      const route = this.shown[k];
      attr(rail.group, { class: route ? `hue-${hueOf(route.from)} ${route.bypassed ? 'muted' : ''}` : 'hidden' });
      if (!route) return;
      attr(rail.track, { d: this.path(k, 0, 1) });
      const [lo, hi] = routeRange(route, p);
      const a = clamp(base + lo);
      const b = clamp(base + hi);
      const pad = Math.max(0, this.notchSize - (b - a)) / 2;
      attr(rail.range, { d: this.path(k, Math.max(0, a - pad), Math.min(1, b + pad)) });
    });

    const armed = state.armed;
    const offering = !!armed && !!p.mod && !this.shown.some((r) => r.from === armed);
    attr(this.offer, { class: offering ? `offer hue-${hueOf(armed!)}` : 'hidden', d: this.path(this.shown.length, 0, 1) });
    this.animate();
  }

  /** Call on every meter update: only the notches move. */
  animate(): void {
    if (!this.shown.length) return;
    const id = this.param();
    const p = info(id);
    const base = norm(id);
    this.shown.forEach((route, k) => {
      const now = clamp(base + routeOffset(route, p, state.meters.sources[sourceIndex.get(route.from) ?? 0]));
      const half = this.notchSize / 2;
      const at = clamp(now, half, 1 - half);
      attr(this.rails[k].notch, { d: route.bypassed ? '' : this.path(k, at - half, at + half) });
    });
  }
}

export const hueOf = (source: string): Hue => sources[sourceIndex.get(source) ?? 0].hue;
