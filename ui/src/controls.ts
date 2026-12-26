import { type Box, Control, type ControlOptions } from './control';
import { info, isOn, norm, onParam, change } from './state';
import { aroundArc, belowTile, besideTile, Rails } from './rails';
import { toNorm, type Hue } from './maths';
import { attr, h, sector, setText, text, uid } from './svg';

// The control archetypes. Each is a picture of its own value: outline is the range,
// fill is the amount.

const isBipolar = (id: string) => info(id).min < 0 && info(id).min === -info(id).max;

/** Text drawn twice: in the neutral, and in the background colour where a fill crosses it. */
class CutText {
  private readonly plain: SVGTextElement;
  private readonly cut: SVGTextElement;

  constructor(parent: Element, clipped: Element, x: number, y: number, size: 'value' | 'label' | 'small', cls = '') {
    this.plain = text('', x, y, size, parent, { class: cls });
    this.cut = text('', x, y, size, clipped, { class: `${cls} over` });
  }
  set(s: string): void {
    setText(this.plain, s);
    setText(this.cut, s);
  }
}

function clipGroup(parent: Element): { clip: SVGRectElement; group: SVGGElement } {
  const id = uid();
  const clip = h('rect', {}, h('clipPath', { id }, h('defs', {}, parent)));
  return { clip, group: h('g', { 'clip-path': `url(#${id})` }, parent) };
}

/** 120 x 220. The core control. */
export class Tile extends Control {
  static readonly w = 120;
  static readonly h = 220;
  private readonly fill: SVGRectElement;
  private readonly clip: SVGRectElement;
  private readonly value: CutText;
  private readonly name: CutText;

  constructor(parent: Element, options: ControlOptions, x: number, y: number) {
    super(parent, options, { x, y, w: Tile.w, h: Tile.h }, 'y', Tile.h, true);
    this.fill = h('rect', { class: 'fill', x, width: Tile.w }, this.el);
    const { clip, group } = clipGroup(this.el);
    this.clip = clip;
    this.value = new CutText(this.el, group, x + 60, y + 79, 'value', 'readout');
    this.name = new CutText(this.el, group, x + 60, y + 185, 'label');
    this.el.append(group);
    this.rails = new Rails(this.el, () => this.param, besideTile(x, y, Tile.w, Tile.h), 3 / Tile.h);
    this.start();
  }

  protected draw(n: number): void {
    const { x, y, w, h: tall } = this.box;
    const fill = Math.max(3, n * tall);
    attr(this.fill, { y: y + tall - fill, height: fill });
    attr(this.clip, { x, width: w, y: y + tall - fill, height: fill });
    this.value.set(this.readout);
    this.name.set(this.label);
  }
}

/** Any width, 60 tall, filling from the left, or from the centre when bipolar. */
export class WideTile extends Control {
  private readonly fill: SVGRectElement;
  private readonly clip: SVGRectElement;
  private readonly value: CutText;
  private readonly name: CutText;

  constructor(parent: Element, options: ControlOptions, x: number, y: number, w: number) {
    super(parent, options, { x, y, w, h: 60 }, 'x', w, true);
    h('rect', { class: 'tint', x, y, width: w, height: 60 }, this.el);
    this.fill = h('rect', { class: 'fill', y, height: 60 }, this.el);
    const { clip, group } = clipGroup(this.el);
    this.clip = clip;
    this.name = new CutText(this.el, group, x + 20, y + 31, 'label', 'left');
    this.value = new CutText(this.el, group, x + w - 20, y + 31, 'label', 'right readout');
    this.el.append(group);
    this.rails = new Rails(this.el, () => this.param, belowTile(x, y, w, 60), 3 / w);
    this.start();
  }

  protected draw(n: number): void {
    const { x, y, w } = this.box;
    const from = isBipolar(this.param) ? 0.5 : 0;
    const a = Math.min(from, n) * w;
    const size = Math.max(3, Math.abs(n - from) * w);
    attr(this.fill, { x: x + a, width: size });
    attr(this.clip, { x: x + a, width: size, y, height: 60 });
    this.name.set(this.label);
    this.value.set(this.readout);
  }
}

/** For things people expect to turn. cx, cy is the centre; the name sits 90 below. */
export class Arc extends Control {
  private readonly fill: SVGPathElement;
  private readonly value: SVGTextElement;
  private readonly name: SVGTextElement;

  constructor(parent: Element, options: ControlOptions, private readonly cx: number, private readonly cy: number) {
    super(parent, options, { x: cx - 60, y: cy - 60, w: 120, h: 175 }, 'y', 220, true, 6);
    h('path', { class: 'tint', d: sector(cx, cy, 60, 42, -135, 135) }, this.el);
    this.fill = h('path', { class: 'fill' }, this.el);
    this.value = text('', cx, cy + 1, 'small', this.el, { class: 'rest readout' });
    this.name = text('', cx, cy + 95, 'label', this.el);
    this.rails = new Rails(this.el, () => this.param, aroundArc(cx, cy), 0.012);
    this.start();
  }

  protected draw(n: number): void {
    const from = isBipolar(this.param) ? 0.5 : 0;
    let a = Math.min(from, n);
    let b = Math.max(from, n);
    if (b - a < 0.012) {
      if (from) a = 0.494;
      b = a + 0.012;
    }
    attr(this.fill, { d: sector(this.cx, this.cy, 60, 42, -135 + 270 * a, -135 + 270 * b) });
    setText(this.value, this.readout);
    setText(this.name, this.label);
  }
}

/** A ring on a line, for settings that nothing modulates. x is the left end. */
export class PenDot extends Control {
  private readonly ink: SVGLineElement;
  private readonly ring: SVGCircleElement;
  private readonly name: SVGTextElement;

  constructor(parent: Element, options: ControlOptions, private readonly x: number, y: number, private readonly w = 140) {
    super(parent, options, { x, y: y - 20, w, h: 72 }, 'x', w, false, 4);
    h('line', { class: 'pen', x1: x, x2: x + w, y1: y, y2: y }, this.el);
    this.ink = h('line', { class: 'ink', y1: y, y2: y }, this.el);
    this.ring = h('circle', { class: 'ring', cy: y, r: 9 }, this.el);
    this.name = text('', x + w / 2, y + 36, 'small', this.el, { class: 'readout' });
    this.el.addEventListener('pointerenter', () => this.refresh());
    this.el.addEventListener('pointerleave', () => this.refresh());
    this.start();
  }

  protected draw(n: number): void {
    const from = isBipolar(this.param) ? 0.5 : 0;
    attr(this.ink, { x1: this.x + from * this.w, x2: this.x + n * this.w });
    attr(this.ring, { cx: this.x + n * this.w });
    // The name gives way to the value while the control has your attention.
    const busy = this.typed !== null || this.el.matches(':hover, .dragging');
    setText(this.name, busy ? this.readout : this.label);
  }
}

/** Two triangles around a small number. cx is the centre; the name sits at y + 175. */
export class Stepper extends Control {
  private readonly value: SVGTextElement;
  private readonly name: SVGTextElement;

  constructor(parent: Element, options: ControlOptions, cx: number, y: number) {
    super(parent, options, { x: cx - 75, y: y + 30, w: 150, h: 180 }, 'y', 400, false, 4);
    const cy = y + 90;
    const arrow = (d: string, by: number) => {
      const button = h('g', { class: 'glyph-button' }, this.el);
      h('path', { class: 'fill', d }, button);
      const hit = h('rect', { class: 'hit', x: by < 0 ? cx - 80 : cx + 35, y: cy - 30, width: 45, height: 60 }, button);
      hit.addEventListener('pointerdown', (e) => {
        e.stopPropagation();
        this.step(by);
      });
      return button;
    };
    const arrows = [arrow(`M${cx - 50},${cy - 16} v32 l-25,-16 Z`, -1), arrow(`M${cx + 50},${cy - 16} v32 l25,-16 Z`, 1)];
    this.value = text('', cx, cy + 1, 'value', this.el, { class: 'readout' });
    this.name = text('', cx, y + 185, 'label', this.el);
    this.start();
    this.el.append(...arrows); // above the drag area
  }

  private step(by: number): void {
    const p = info(this.param);
    change(this.param, norm(this.param) + by / (p.max - p.min));
  }

  protected draw(): void {
    setText(this.value, this.readout);
    setText(this.name, this.label);
  }
}

//------------------------------------------------------------------------------
// Pickers

/** Lays words out left to right from x, or right to left when anchored right. */
export class WordRow {
  readonly el: SVGGElement;
  private at: number;

  constructor(parent: Element, x: number, private readonly y: number, private readonly gap = 40, hue: Hue = 'osc') {
    this.el = h('g', { class: `words hue-${hue}` }, parent);
    this.at = x;
  }

  add(word: string, press: () => void, size: 'label' | 'small' = 'label', cls = ''): SVGGElement {
    const g = h('g', { class: `option ${cls}`, tabindex: 0, role: 'button', 'aria-label': word }, this.el);
    const t = text(word, this.at, this.y, size, g, { class: 'left' });
    const w = Math.max(t.getComputedTextLength(), 12);
    h('rect', { class: 'mark', x: this.at, y: this.y + 26, width: w, height: 3 }, g);
    const pad = Math.min(this.gap / 2, 20);
    const hit = h('rect', { class: 'hit', x: this.at - pad, y: this.y - 26, width: w + 2 * pad, height: 58 }, g);
    hit.addEventListener('pointerdown', (e) => e.button === 0 && press());
    g.addEventListener('keydown', (e) => {
      if (e.key === 'Enter' || e.key === ' ') {
        press();
        e.preventDefault();
      }
    });
    this.at += w + this.gap;
    return g;
  }

  space(units: number): void {
    this.at += units;
  }
}

/** One choice from a short list: the chosen word takes the hue and an underline. */
export function choicePicker(row: WordRow, param: string, enabled?: () => boolean, by: string[] = []): void {
  const p = info(param);
  const options = p.choices!.map((word, i) => row.add(word, () => change(param, toNorm(p, i))));
  const refresh = () => {
    const now = Math.round(norm(param) * (p.choices!.length - 1));
    options.forEach((o, i) => o.classList.toggle('on', i === now && (!enabled || enabled())));
  };
  onParam([param, ...by], refresh);
  refresh();
}

/** A word that switches something on and off, drawn by the same rule. */
export function wordToggle(row: WordRow, param: string, word = info(param).label): void {
  const g = row.add(word, () => change(param, isOn(param) ? 0 : 1));
  const refresh = () => {
    g.classList.toggle('on', isOn(param));
    attr(g, { 'aria-pressed': isOn(param) ? 'true' : 'false' });
  };
  onParam(param, refresh);
  refresh();
}

/** A drawn button, for the utility glyphs. */
export function glyphButton(parent: Element, name: string, box: Box, paths: Array<[cls: 'icon' | 'solid', d: string]>, press: () => void): SVGGElement {
  const g = h('g', { class: 'glyph-button', tabindex: 0, role: 'button', 'aria-label': name }, parent);
  for (const [cls, d] of paths) h('path', { class: cls, d }, g);
  const title = h('title', {}, g);
  title.textContent = name;
  const hit = h('rect', { class: 'hit', x: box.x, y: box.y, width: box.w, height: box.h }, g);
  hit.addEventListener('pointerdown', (e) => e.button === 0 && press());
  g.addEventListener('keydown', (e) => e.key === 'Enter' && press());
  return g;
}
