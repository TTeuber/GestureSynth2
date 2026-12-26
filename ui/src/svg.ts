export type Attrs = Record<string, string | number | undefined>;

/** Creates an SVG element: h('rect', { x: 0, class: 'fill' }, parent) */
export function h<K extends keyof SVGElementTagNameMap>(tag: K, attrs: Attrs = {}, parent?: Element): SVGElementTagNameMap[K] {
  const e = document.createElementNS('http://www.w3.org/2000/svg', tag);
  attr(e, attrs);
  parent?.append(e);
  return e;
}

const cache = new WeakMap<Element, Map<string, string>>();

/** Sets attributes, skipping any that have not changed, so redrawing at 60 fps stays cheap. */
export function attr(e: Element, attrs: Attrs): void {
  let known = cache.get(e);
  if (!known) cache.set(e, (known = new Map()));
  for (const [k, v] of Object.entries(attrs)) {
    if (v === undefined) continue;
    const s = typeof v === 'number' ? String(Math.round(v * 100) / 100) : v;
    if (known.get(k) === s) continue;
    known.set(k, s);
    e.setAttribute(k, s);
  }
}

export type TextSize = 'numeral' | 'value' | 'label' | 'small';

export function text(content: string, x: number, y: number, size: TextSize, parent: Element, extra: Attrs = {}): SVGTextElement {
  const { class: cls, ...rest } = extra;
  const t = h('text', { x, y, class: `t-${size} ${cls ?? ''}`, ...rest }, parent);
  t.textContent = content;
  return t;
}
export function setText(t: SVGTextElement, s: string): void {
  if (t.textContent !== s) t.textContent = s;
}

let pen: CanvasRenderingContext2D | undefined;
/** Shortens small text to fit, measured without drawing it so hidden pages work too. */
export function fit(s: string, width: number): string {
  pen ??= document.createElement('canvas').getContext('2d')!;
  pen.font = `500 30px ${getComputedStyle(document.body).fontFamily}`;
  const wide = (t: string) => pen!.measureText(t).width;
  let short = s;
  while (short.length > 2 && wide(short) > width) short = `${short.replace(/\.$/, '').slice(0, -1).trimEnd()}.`;
  return short;
}

let ids = 0;
export const uid = () => `g${++ids}`;

const polar = (cx: number, cy: number, r: number, deg: number): [number, number] => {
  const a = ((deg - 90) * Math.PI) / 180;
  return [cx + r * Math.cos(a), cy + r * Math.sin(a)];
};
const n = (v: number) => Math.round(v * 100) / 100;

/** An annular sector from angle a to b, in degrees clockwise from the top. */
export function sector(cx: number, cy: number, outer: number, inner: number, a: number, b: number): string {
  if (b < a) [a, b] = [b, a];
  const large = b - a > 180 ? 1 : 0;
  const [x1, y1] = polar(cx, cy, outer, a);
  const [x2, y2] = polar(cx, cy, outer, b);
  const [x3, y3] = polar(cx, cy, inner, b);
  const [x4, y4] = polar(cx, cy, inner, a);
  return `M${n(x1)},${n(y1)} A${outer},${outer} 0 ${large} 1 ${n(x2)},${n(y2)} L${n(x3)},${n(y3)} A${inner},${inner} 0 ${large} 0 ${n(x4)},${n(y4)} Z`;
}

/** Points to a path. */
export function line(points: Array<[number, number]>): string {
  let d = '';
  for (let i = 0; i < points.length; i++) d += `${i ? 'L' : 'M'}${n(points[i][0])},${n(points[i][1])}`;
  return d;
}

let root: SVGSVGElement;
export const setRoot = (r: SVGSVGElement) => (root = r);

/** Pointer position in the page's 1600-wide units. */
export function toUnits(e: { clientX: number; clientY: number }): [number, number] {
  const m = root.getScreenCTM();
  if (!m) return [0, 0];
  return [(e.clientX - m.e) / m.a, (e.clientY - m.f) / m.d];
}

/** The other way round: where a point is in the window, and how many pixels a unit is. */
export function toClient(x: number, y: number): [number, number, number] {
  const m = root.getScreenCTM()!;
  return [x * m.a + m.e, y * m.d + m.f, m.a];
}
