import { buildRows } from './build';
import { WordRow } from './controls';
import { onDrag } from './drag';
import { envPicture, fullLabel } from './heroes';
import { bands, curveParams, envRows, kMargin, kRight, lfoRows, routeSlot } from './layout';
import { clamp, curve, type Point, type Route, shapeAt, sourceIndex, sources } from './maths';
import { openMacroName, openRouteMenu } from './menus';
import { arm, begin, commit, editRoute, end, kMaxRoutes, norm, on, onParam, reset, send, set, setRoutes, setShape, sourceName, state, value } from './state';
import { attr, h, line, setText, text, uid } from './svg';
import { trace } from './waves';

// The mod page: an editor for whichever source is selected, and every route.

const box = { x: kMargin, y: bands.hero.y, w: kRight - kMargin, h: bands.hero.h };
const base = box.y + box.h;
const closed = (points: Array<[number, number]>) => `${line(points)}L${points[points.length - 1][0]},${base}L${points[0][0]},${base}Z`;

export function modPage(parent: SVGGElement): void {
  const panels = new Map<string, SVGGElement>();
  for (const s of sources) {
    const panel = h('g', { class: `hidden hue-${s.hue}` }, parent);
    panels.set(s.id, panel);
    const n = Number(s.id.slice(-1));
    const shown = () => state.selected === s.id;
    if (s.hue === 'lfo') lfoEditor(panel, n, shown);
    else if (s.hue === 'env') {
      envPicture(panel, n, box, 'mod', true, shown);
      buildRows(panel, envRows(n));
      const hint = n === 1 ? 'env 1 always shapes the level' : 'drag the picture, or type a number into a control';
      text(hint, kMargin, bands.words, 'small', panel, { class: 'left quiet' });
    } else if (s.id.startsWith('macro')) macroEditor(panel, n);
    else if (curveParams[s.id]) curveEditor(panel, s.id, curveParams[s.id]);
    else levelView(panel, s.id);
  }
  const show = () => panels.forEach((panel, id) => panel.classList.toggle('hidden', id !== state.selected));
  on('selected', show);
  show();
  routeList(parent);
}

//------------------------------------------------------------------------------

const presetShapes: Point[][] = [
  [[0, 0.5, 0.28], [0.25, 1, -0.28], [0.5, 0.5, 0.28], [0.75, 0, -0.28], [1, 0.5, 0]],
  [[0, 0, 0], [0.5, 1, 0], [1, 0, 0]],
  [[0, 1, 0], [1, 0, 0]],
  [[0, 0, 0], [1, 1, 0]],
  [[0, 1, 0], [0.5, 1, 0], [0.5, 0, 0], [1, 0, 0]],
  [[0, 1, 0.7], [1, 0, 0]],
  [[0, 0.1, 0], [0.25, 0.1, 0], [0.25, 0.55, 0], [0.5, 0.55, 0], [0.5, 0.3, 0], [0.75, 0.3, 0], [0.75, 1, 0], [1, 1, 0]],
];
const kMaxPoints = 16;

function lfoEditor(parent: SVGGElement, n: number, shown: () => boolean): void {
  const i = n - 1;
  const fill = h('path', { class: 'fill' }, parent);
  const cursor = h('rect', { class: 'accent inert', y: box.y, width: 3 }, parent);
  const handles = h('g', {}, parent);
  const hit = h('rect', { class: 'hit', x: box.x, y: box.y, width: box.w, height: box.h }, parent);
  buildRows(parent, lfoRows(n));

  const X = (t: number) => box.x + box.w * t;
  const Y = (v: number) => box.y + box.h * (1 - v);
  const points = () => state.shapes[i];
  const drawn = () => Math.round(value(`lfo${n}_mode`)) === 0;

  // The random modes have no shape to draw, so they show what they have been doing.
  const history = new Float32Array(170).fill(0.5);

  const draw = () => {
    if (drawn()) {
      attr(fill, { d: closed(trace(box.x, box.y, box.w, box.h, 340, (t) => shapeAt(points(), t))) });
      const list = points();
      while (handles.children.length < list.length) h('rect', { class: 'handle inert', width: 20, height: 20 }, handles);
      while (handles.children.length > list.length) handles.lastElementChild!.remove();
      list.forEach(([x, y], k) => attr(handles.children[k], { x: clamp(X(x) - 10, box.x, box.x + box.w - 20), y: clamp(Y(y) - 10, box.y, base - 20) }));
    } else {
      attr(fill, { d: closed(trace(box.x, box.y, box.w, box.h, history.length - 1, (_, k) => 0.02 + 0.96 * history[k])) });
      handles.replaceChildren();
    }
  };
  on('shapes', draw);
  onParam(`lfo${n}_mode`, draw);
  draw();

  on('meters', () => {
    if (state.page !== 'mod' || !shown()) return;
    if (drawn()) {
      const t = state.meters.lfoPhase[i];
      const v = Math.max(0.01, shapeAt(points(), t));
      attr(cursor, { class: 'accent inert', x: X(t) - 1.5, y: Y(v), height: box.h * v });
    } else {
      history.copyWithin(0, 1);
      history[history.length - 1] = state.meters.sources[i] * 0.5 + 0.5;
      attr(cursor, { class: 'hidden' });
      draw();
    }
  });

  // Drag a point to move it, the line between two points to bend it. Double-click
  // to add a point, or to remove the one under the pointer.
  const nearest = (x: number, y: number) => {
    let best = -1;
    let distance = 32;
    points().forEach(([px, py], k) => {
      const d = Math.hypot(X(px) - x, Y(py) - y);
      if (d < distance) [best, distance] = [k, d];
    });
    return best;
  };
  const edit = (k: number, p: Point) => setShape(i, points().map((old, j) => (j === k ? p : old)));

  onDrag(
    hit,
    (x, y) => {
      if (!drawn()) return;
      const k = nearest(x, y);
      if (k >= 0) {
        return (d) => {
          const list = points();
          const [px, , c] = list[k];
          const ends = k === 0 || k === list.length - 1;
          const nx = ends ? px : clamp((d.x - box.x) / box.w, list[k - 1][0], list[k + 1][0]);
          edit(k, [snap(nx, 32), snap(clamp((base - d.y) / box.h), 24), c]);
        };
      }
      const t = (x - box.x) / box.w;
      const segment = Math.max(0, points().findIndex(([px], j) => j > 0 && t <= px) - 1);
      return (d) => {
        const [px, py, c] = points()[segment];
        const rising = points()[segment + 1][1] >= py;
        edit(segment, [px, py, clamp(c + ((rising ? 1 : -1) * d.dy) / 260, -1, 1)]);
      };
    },
    (moved) => moved && commit(),
  );
  hit.addEventListener('dblclick', (e) => {
    if (!drawn()) return;
    const m = (hit as SVGGraphicsElement).getScreenCTM()!;
    const x = (e.clientX - m.e) / m.a;
    const y = (e.clientY - m.f) / m.d;
    const k = nearest(x, y);
    const list = points();
    if (k > 0 && k < list.length - 1) {
      setShape(i, list.filter((_, j) => j !== k));
    } else if (k < 0 && list.length < kMaxPoints) {
      const p: Point = [snap(clamp((x - box.x) / box.w), 32), snap(clamp((base - y) / box.h), 24), 0];
      const at = list.findIndex(([px]) => px > p[0]);
      setShape(i, [...list.slice(0, at), p, ...list.slice(at)]);
    } else return;
    commit();
  });

  // Starting points
  const glyphs = h('g', {}, parent);
  const place = () => glyphs.classList.toggle('hidden', !drawn());
  onParam(`lfo${n}_mode`, place);
  place();
  presetShapes.forEach((shape, k) => {
    const x = kRight - 40 - (presetShapes.length - 1 - k) * 62;
    const y = bands.words - 16;
    const g = h('g', { class: 'option', tabindex: 0, role: 'button', 'aria-label': `shape ${k + 1}` }, glyphs);
    h('path', { class: 'glyph', d: line(trace(x, y, 40, 30, 40, (t) => shapeAt(shape, t))) }, g);
    const area = h('rect', { class: 'hit', x: x - 11, y: y - 14, width: 62, height: 58 }, g);
    area.addEventListener('pointerdown', () => {
      setShape(i, shape.map((p) => [...p] as Point));
      commit();
    });
  });
}

const snap = (v: number, parts: number) => {
  const s = Math.round(v * parts) / parts;
  return Math.abs(v - s) < 0.006 ? s : v;
};

//------------------------------------------------------------------------------
// Macros and performance sources: one big level with its number inside

function bigLevel(parent: SVGGElement, title: string): { set(level: number, readout: string, name?: string): void; hit: SVGRectElement } {
  h('rect', { class: 'tint', x: box.x, y: box.y, width: box.w, height: box.h }, parent);
  const fill = h('rect', { class: 'fill', x: box.x, y: box.y, height: box.h }, parent);
  const id = uid();
  const clip = h('rect', { x: box.x, y: box.y, height: box.h }, h('clipPath', { id }, h('defs', {}, parent)));
  const cut = h('g', { 'clip-path': `url(#${id})` }, parent);
  const both = (x: number, y: number, size: 'numeral' | 'label', cls: string) => [
    parent.insertBefore(text('', x, y, size, parent, { class: cls }), cut),
    text('', x, y, size, cut, { class: `${cls} over` }),
  ];
  const number = both(box.x + 40, box.y + 110, 'numeral', 'left');
  const label = both(box.x + 46, base - 50, 'label', 'left');
  const hit = h('rect', { class: 'hit', x: box.x, y: box.y, width: box.w, height: box.h }, parent);
  return {
    hit,
    set(level, readout, name = title) {
      const w = Math.max(3, clamp(level) * box.w);
      attr(fill, { width: w });
      attr(clip, { width: w });
      number.forEach((t) => setText(t, readout));
      label.forEach((t) => setText(t, name));
    },
  };
}

function macroEditor(parent: SVGGElement, n: number): void {
  const id = `macro${n}`;
  const big = bigLevel(parent, id);
  const draw = () => big.set(norm(id), String(Math.round(norm(id) * 100)), state.macros[n - 1] || `macro ${n}`);
  onParam(id, draw);
  on('macros', draw);
  draw();
  let v = 0;
  onDrag(
    big.hit,
    () => {
      v = norm(id);
      begin(id);
      return (d) => set(id, (v = clamp(v + (d.dx + d.dy) / box.w)));
    },
    () => end(id),
  );
  big.hit.addEventListener('dblclick', () => reset(id));
  const words = new WordRow(parent, kMargin, bands.words, 40, 'you');
  words.add('rename', () => openMacroName(n - 1));
  text('drag its name below onto anything it should move', kRight, bands.words, 'small', parent, { class: 'right quiet' });
}

const notes: Record<string, string> = {
  wheel: 'mod wheel, or the bar left of the keys',
  bend: 'pitch wheel, or slide sideways on a key',
  slide: 'mpe slide, cc 74, or slide up a key',
  expression: 'pedal, cc 11',
  random: 'a new value for every note',
  velocity: 'how hard a key is played',
  key: 'low notes to high notes',
  pressure: 'aftertouch, or slide up a key',
};

function levelView(parent: SVGGElement, id: string): void {
  const index = sourceIndex.get(id)!;
  const big = bigLevel(parent, sources[index].label);
  const draw = () => {
    if (state.page !== 'mod' || state.selected !== id) return;
    const v = state.meters.sources[index];
    big.set(sources[index].bipolar ? v * 0.5 + 0.5 : v, String(Math.round(v * 100) || 0));
  };
  on('meters', draw);
  on('selected', draw);
  on('page', draw);
  big.set(sources[index].bipolar ? 0.5 : 0, '0');
  text(notes[id], kMargin, bands.words, 'small', parent, { class: 'left quiet' });
  if (id === 'wheel') onDrag(big.hit, () => (d) => send({ t: 'wheel', v: clamp((d.x - box.x) / box.w) }));
}

/** How a source responds: what comes in along the bottom, what goes out going up. */
function curveEditor(parent: SVGGElement, id: string, param: string): void {
  const index = sourceIndex.get(id)!;
  const fill = h('path', { class: 'fill' }, parent);
  const cursor = h('rect', { class: 'accent inert', width: 3 }, parent);
  const draw = () => attr(fill, { d: closed(trace(box.x, box.y, box.w, box.h, 200, (t) => Math.max(0.01, curve(t, value(param))))) });
  onParam(param, draw);
  draw();
  on('meters', () => {
    if (state.page !== 'mod' || state.selected !== id) return;
    const v = state.meters.sources[index];
    const out = sources[index].bipolar ? v * 0.5 + 0.5 : v;
    // The meter reads the output, so find the input that gives it.
    let lo = 0;
    let hi = 1;
    for (let k = 0; k < 12; k++) {
      const mid = (lo + hi) / 2;
      if (curve(mid, value(param)) < out) lo = mid;
      else hi = mid;
    }
    attr(cursor, { class: state.meters.voices ? 'accent inert' : 'hidden', x: box.x + lo * (box.w - 3), y: base - out * box.h, height: Math.max(3, out * box.h) });
  });
  const hit = h('rect', { class: 'hit', x: box.x, y: box.y, width: box.w, height: box.h }, parent);
  let v = 0;
  onDrag(
    hit,
    () => {
      v = norm(param);
      begin(param);
      return (d) => set(param, (v = clamp(v + d.dy / 400)));
    },
    () => end(param),
  );
  hit.addEventListener('dblclick', () => reset(param));
  text(`${notes[id]}: drag to change the response`, kMargin, bands.words, 'small', parent, { class: 'left quiet' });
}

//------------------------------------------------------------------------------
// Every route as a bipolar tile in its source's hue

function routeList(parent: SVGGElement): void {
  const el = h('g', {}, parent);
  const empty = text('nothing is moving yet: drag a source from the strip below onto any control', 800, routeSlot(2).y + 52, 'small', el, { class: 'quiet' });

  const rows = Array.from({ length: kMaxRoutes }, (_, i) => {
    const { x, y, w } = routeSlot(i);
    const tall = 56;
    const g = h('g', { class: 'ctl hidden' }, el);
    const tint = h('rect', { class: 'tint', x, y, width: w, height: tall }, g);
    const fill = h('rect', { class: 'fill', y, height: tall }, g);
    const id = uid();
    const clip = h('rect', { y, height: tall }, h('clipPath', { id }, h('defs', {}, g)));
    const cut = h('g', { 'clip-path': `url(#${id})` }, g);
    const both = (tx: number, cls: string) => [
      g.insertBefore(text('', tx, y + 29, 'small', g, { class: cls }), cut),
      text('', tx, y + 29, 'small', cut, { class: `${cls} over` }),
    ];
    const texts = { from: both(x + 16, 'left'), to: both(x + 108, 'left'), depth: both(x + w - 56, 'right'), sign: both(x + w - 26, '') };
    const hit = h('rect', { class: 'hit', x, y, width: w - 48, height: tall }, g);
    const signHit = h('rect', { class: 'hit', x: x + w - 48, y, width: 48, height: tall }, g);
    h('title', {}, signHit).textContent = 'swing both ways, or one way only';

    const route = (): Route | undefined => state.routes[i];
    let depth = 0;
    onDrag(
      hit,
      () => {
        depth = route()!.depth;
        g.classList.add('dragging');
        return (d) => {
          depth = clamp(depth + (d.dx * 2) / w, -1, 1);
          editRoute(route()!, { depth });
        };
      },
      (moved) => {
        g.classList.remove('dragging');
        if (moved) commit();
        else arm(state.armed === route()!.from ? null : route()!.from);
      },
    );
    hit.addEventListener('dblclick', () => {
      arm(null);
      setRoutes(state.routes.filter((r) => r !== route()));
      commit();
    });
    hit.addEventListener('contextmenu', (e) => {
      e.preventDefault();
      openRouteMenu(route()!, { x, y, w, h: tall });
    });
    signHit.addEventListener('pointerdown', () => {
      editRoute(route()!, { bipolar: !route()!.bipolar });
      commit();
    });

    return () => {
      const r = route();
      if (!r) return attr(g, { class: 'ctl hidden' });
      const s = sources[sourceIndex.get(r.from)!];
      attr(g, { class: `ctl hue-${s.hue} ${r.bypassed ? 'bypassed' : ''} ${state.armed && state.armed !== r.from ? 'untouched' : ''}` });
      const a = Math.min(0, r.depth) / 2 + 0.5;
      const size = Math.max(3, (Math.abs(r.depth) / 2) * w);
      attr(fill, { x: x + a * w, width: size });
      attr(clip, { x: x + a * w, width: size });
      attr(tint, { x });
      const name = sourceName(s.id);
      const put = (t: SVGTextElement[], value: string) => t.forEach((e) => setText(e, value));
      put(texts.from, name.length > 7 ? name.slice(0, 7) : name);
      put(texts.to, fullLabel(r.to));
      put(texts.depth, String(Math.round(r.depth * 100)));
      put(texts.sign, r.bipolar ? '±' : '+');
    };
  });

  const draw = () => {
    empty.classList.toggle('hidden', state.routes.length > 0);
    rows.forEach((row) => row());
  };
  on('routes', draw);
  on('armed', draw);
  on('macros', draw);
  draw();
}
