import { kDepthTravel, type Target, targetAt } from './control';
import { onDrag } from './drag';
import { type Slot, strip } from './layout';
import { clamp, type Route, shapeAt, sourceIndex, sources } from './maths';
import { openMacroName } from './menus';
import { arm, begin, commit, end, findRoute, norm, on, onParam, reset, select, set, setDepth, setRoutes, showPage, state } from './state';
import { attr, fit, h, line, setText, text } from './svg';
import { envAt, envPosition, trace } from './waves';

// The gesture the synth is named after: pick up a source and drop it on what it
// should move. The strip along the bottom holds every source, always in reach.

export function sourceStrip(parent: SVGGElement, overlay: SVGGElement): void {
  const drop = new Drop(overlay);
  for (const slot of strip.pictures) {
    const g = sourceGroup(parent, slot.source);
    const n = Number(slot.source.slice(-1));
    if (slot.source.startsWith('lfo')) lfoPicture(g, n, slot);
    else if (slot.source.startsWith('env')) envPictureSmall(g, n, slot);
    const macro = slot.source.startsWith('macro');
    if (macro) macroPicture(g, n, slot);

    const name = text(sources[sourceIndex.get(slot.source)!].label, slot.x + slot.w / 2, slot.y + 97, 'small', g, { class: 'name' });
    if (macro) {
      const rename = () => setText(name, fit(state.macros[n - 1] || `mac ${n}`, 100));
      on('macros', rename);
      rename();
    }
    h('rect', { class: 'mark', x: slot.x, y: slot.y + 119, width: slot.w, height: 3 }, g);
    // A macro's body is its value; its name is what you drag.
    const y = macro ? slot.y + slot.h + 6 : slot.y;
    grab(g, slot.source, { ...slot, x: slot.x - 10, w: slot.w + 20, y, h: slot.y + 124 - y }, drop);
  }

  for (const slot of strip.words) {
    const g = sourceGroup(parent, slot.source);
    const s = sources[sourceIndex.get(slot.source)!];
    text(s.label, slot.x + 12, slot.y + 15, 'small', g, { class: 'left name' });
    const level = h('rect', { class: 'fill', x: slot.x, width: 4 }, g);
    h('rect', { class: 'track', x: slot.x, y: slot.y + 4, width: 4, height: 22 }, g);
    g.append(level);
    const draw = () => {
      const v = state.meters.sources[sourceIndex.get(slot.source)!];
      const from = s.bipolar ? 0.5 : 0;
      const to = s.bipolar ? v * 0.5 + 0.5 : v;
      attr(level, { y: slot.y + 4 + 22 * (1 - Math.max(from, to)), height: Math.max(s.bipolar ? 3 : 0, 22 * Math.abs(to - from)) });
    };
    on('meters', draw);
    draw();
    grab(g, slot.source, { ...slot, x: slot.x - 6, w: slot.w + 10 }, drop);
  }
}

function sourceGroup(parent: Element, id: string): SVGGElement {
  const s = sources[sourceIndex.get(id)!];
  const g = h('g', { class: `source hue-${s.hue}` }, parent);
  on('armed', () => g.classList.toggle('armed-source', state.armed === id));
  return g;
}

function grab(g: SVGGElement, id: string, box: { x: number; y: number; w: number; h: number }, drop: Drop): void {
  const hit = h('rect', { class: 'hit', x: box.x, y: box.y, width: box.w, height: box.h, tabindex: 0, role: 'button', 'aria-label': `source ${id}` }, g);
  onDrag(
    hit,
    (x, y) => {
      drop.lift(id, x, y, g);
      return (d) => drop.move(d.x, d.y, d.dy);
    },
    () => {
      if (drop.release()) return;
      // A plain click shows what the source moves; another click lets go.
      arm(state.armed === id ? null : id);
      select(id);
    },
  );
  hit.addEventListener('dblclick', () => {
    select(id);
    showPage('mod');
  });
  hit.addEventListener('contextmenu', (e) => {
    e.preventDefault();
    if (id.startsWith('macro')) openMacroName(Number(id.slice(-1)) - 1);
  });
}

/** A source in the hand. */
class Drop {
  private readonly thread: SVGPathElement;
  private readonly tip: SVGRectElement;
  private readonly amount: SVGTextElement;
  private from = { x: 0, y: 0 };
  private source = '';
  private flying = false;
  private target: Target | null = null;
  private caught = false; // held still over a control: up and down now sets the depth
  private depth = 0;
  private before: Route[] = [];
  private timer = 0;

  constructor(overlay: SVGGElement) {
    const g = h('g', { class: 'inert' }, overlay);
    this.thread = h('path', { class: 'stroke hidden' }, g);
    this.tip = h('rect', { class: 'fill hidden', width: 16, height: 16 }, g);
    this.amount = text('', 0, 0, 'label', g, { class: 'hidden' });
  }

  lift(source: string, x: number, y: number, g: Element): void {
    this.source = source;
    this.from = { x, y };
    this.flying = false;
    this.before = state.routes;
    const hue = [...g.classList].find((c) => c.startsWith('hue-'))!;
    (this.thread.parentNode as Element).setAttribute('class', `inert ${hue}`);
  }

  move(x: number, y: number, dy: number): void {
    if (!this.flying) {
      if (Math.hypot(x - this.from.x, y - this.from.y) < 12) return;
      this.flying = true;
      arm(this.source);
    }
    if (this.caught && this.target) {
      const b = this.target.box;
      if (x < b.x - 30 || x > b.x + b.w + 30) this.let_go();
      else {
        this.depth = clamp(this.depth + dy / kDepthTravel, -1, 1);
        setDepth(this.source, this.target.param, this.depth);
      }
    }
    if (!this.caught) {
      const under = targetAt(x, y);
      if (under !== this.target) {
        this.let_go();
        if (under) this.over(under);
      }
      if (this.target) this.wait();
    }
    this.draw(x, y);
  }

  private over(target: Target): void {
    this.target = target;
    this.depth = findRoute(this.source, target.param)?.depth ?? 0.25;
    if (setDepth(this.source, target.param, this.depth)) target.highlight(true);
    else this.target = null; // every slot is taken
  }
  private wait(): void {
    clearTimeout(this.timer);
    this.timer = window.setTimeout(() => (this.caught = this.target !== null), 220);
  }
  private let_go(): void {
    clearTimeout(this.timer);
    this.target?.highlight(false);
    this.target = null;
    this.caught = false;
    if (state.routes !== this.before) setRoutes(this.before);
  }

  /** True if this was a drag rather than a click. */
  release(): boolean {
    clearTimeout(this.timer);
    this.target?.highlight(false);
    const dropped = this.target !== null;
    this.target = null;
    this.caught = false;
    for (const e of [this.thread, this.tip, this.amount]) attr(e, { class: 'hidden' });
    if (this.flying) {
      if (dropped) commit();
      else arm(null);
    }
    return this.flying;
  }

  private draw(x: number, y: number): void {
    const end = this.target ? { x: this.target.box.x + this.target.box.w / 2, y: Math.min(Math.max(y, this.target.box.y), this.target.box.y + this.target.box.h) } : { x, y };
    attr(this.thread, { class: 'stroke', d: `M${this.from.x},${this.from.y}L${end.x},${end.y}` });
    attr(this.tip, { class: 'fill', x: end.x - 8, y: end.y - 8 });
    attr(this.amount, { class: this.target && !this.target.showsDepth ? 't-label' : 'hidden', x: end.x, y: (this.target?.box.y ?? y) - 28 });
    setText(this.amount, String(Math.round(this.depth * 100)));
  }
}

//------------------------------------------------------------------------------

function lfoPicture(g: SVGGElement, n: number, s: Slot): void {
  const path = h('path', { class: 'stroke' }, g);
  const dot = h('rect', { class: 'handle', width: 10, height: 10 }, g);
  const random = () => Math.round(norm(`lfo${n}_mode`) * 2);
  const steps = [0.2, 0.75, 0.45, 0.95, 0.3];
  const draw = () => {
    const mode = random();
    const f = (t: number) => {
      if (mode === 0) return shapeAt(state.shapes[n - 1], t);
      const k = Math.min(4, Math.floor(t * 5));
      if (mode === 1) return steps[k];
      const u = t * 4 - Math.min(3, Math.floor(t * 4));
      const a = steps[Math.min(3, Math.floor(t * 4))];
      const b = steps[Math.min(3, Math.floor(t * 4)) + 1];
      return a + (b - a) * (0.5 - 0.5 * Math.cos(Math.PI * u));
    };
    attr(path, { d: line(trace(s.x, s.y + 5, s.w, s.h - 10, 60, f)) });
  };
  on('shapes', draw);
  onParam(`lfo${n}_mode`, draw);
  draw();
  const follow = () => {
    const x = random() === 0 ? state.meters.lfoPhase[n - 1] : 0.5;
    const y = state.meters.sources[n - 1] * 0.5 + 0.5;
    attr(dot, { x: s.x - 5 + s.w * x, y: s.y + (s.h - 10) * (1 - y) });
  };
  on('meters', follow);
  follow();
}

function envPictureSmall(g: SVGGElement, n: number, s: Slot): void {
  const path = h('path', { class: 'stroke' }, g);
  const dot = h('rect', { class: 'handle hidden', width: 10, height: 10 }, g);
  const draw = () => attr(path, { d: line(trace(s.x, s.y + 5, s.w, s.h - 10, 60, (t) => envAt(n, t))) });
  onParam(['a', 'd', 's', 'r', 'ac', 'dc', 'rc'].map((p) => `env${n}_${p}`), draw);
  draw();
  on('meters', () => {
    const stage = state.meters.envStage[n - 1];
    const x = envPosition(n, stage, state.meters.envProgress[n - 1]);
    attr(dot, { class: stage ? 'handle' : 'handle hidden', x: s.x - 5 + s.w * x, y: s.y + (s.h - 10) * (1 - state.meters.sources[3 + n]) });
  });
}

function macroPicture(g: SVGGElement, n: number, s: Slot): void {
  const id = `macro${n}`;
  h('rect', { class: 'tint', x: s.x + 1.5, y: s.y + 1.5, width: s.w - 3, height: s.h - 3 }, g);
  const fill = h('rect', { class: 'fill', x: s.x, width: s.w }, g);
  const draw = () => {
    const size = Math.max(3, norm(id) * s.h);
    attr(fill, { y: s.y + s.h - size, height: size });
  };
  onParam(id, draw);
  draw();
  const hit = h('rect', { class: 'hit', x: s.x - 6, y: s.y - 6, width: s.w + 12, height: s.h + 12, 'data-param': id }, g);
  let v = 0;
  onDrag(
    hit,
    () => {
      v = norm(id);
      begin(id);
      return (d) => set(id, (v = clamp(v + d.dy / 160)));
    },
    () => end(id),
  );
  hit.addEventListener('dblclick', () => reset(id));
  hit.addEventListener('wheel', (e) => {
    e.preventDefault();
    set(id, norm(id) - e.deltaY / 1500);
    commit();
  }, { passive: false });
}
