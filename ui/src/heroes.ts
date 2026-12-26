import { addTarget, type Box, type Target } from './control';
import { onDrag } from './drag';
import { bands, kMargin, kRight } from './layout';
import { clamp, type Hue, lerp } from './maths';
import { begin, commit, end, info, isOn, norm, on, onParam, reset, set, state, value } from './state';
import { attr, h, line, text } from './svg';
import { atHz, envAt, envPosition, envStages, filterResponse, heightOfDb, hzAt, moving, oscillator, still, trace } from './waves';

// The one large picture on each page. They are all solid silhouettes standing on the
// same base line, and every one of them is also a control.

const { y: top, h: tall } = bands.hero;
const base = top + tall;

const closed = (points: Array<[number, number]>, floor: number) =>
  `${line(points)}L${points[points.length - 1][0]},${floor}L${points[0][0]},${floor}Z`;

/** Runs `draw` whenever one of the parameters changes and, while `page` is open, on every meter update. */
function redraw(params: string[], draw: () => void): void {
  onParam(params, draw);
  draw();
}
function animate(page: string, draw: () => void): void {
  on('meters', () => state.page === page && draw());
  on('page', draw);
  on('routes', draw);
}

/** Part of a hero that sources can be dropped on. */
class Region implements Target {
  readonly el: SVGGElement;
  constructor(parent: Element, hue: Hue, readonly param: string, readonly box: Box) {
    this.el = h('g', { class: `region hue-${hue}` }, parent);
    addTarget(this);
    const refresh = () => this.el.classList.toggle('untouched', !!state.armed && !state.routes.some((r) => r.from === state.armed && r.to === param));
    on('armed', refresh);
    on('routes', refresh);
  }
  highlight(isOn: boolean): void {
    this.el.classList.toggle('target', isOn);
  }
}

/** Drags that move two parameters at once. */
export function dragPair(el: Element, across: string | null, up: string | null, box: Box): void {
  const both = [across, up].filter((p): p is string => !!p);
  let n = [0, 0];
  onDrag(
    el,
    () => {
      n = [across ? norm(across) : 0, up ? norm(up) : 0];
      both.forEach(begin);
      return (d) => {
        n = [clamp(n[0] + d.dx / box.w), clamp(n[1] + d.dy / box.h)];
        if (across) set(across, n[0]);
        if (up) set(up, n[1]);
      };
    },
    () => both.forEach(end),
  );
  el.addEventListener('dblclick', () => both.forEach(reset));
}

const handle = (parent: Element) => h('rect', { class: 'handle inert', width: 20, height: 20 }, parent);
const putHandle = (e: Element, x: number, y: number) => attr(e, { x: x - 10, y: y - 10 });

//------------------------------------------------------------------------------
// Synth: one line from oscillator to filter to envelope, the way the sound goes

export function synthHero(parent: SVGGElement): void {
  const osc: Box = { x: kMargin, y: top, w: 640, h: tall };
  const filter: Box = { x: 760, y: top, w: 380, h: tall };
  const env: Box = { x: 1140, y: top, w: kRight - 1140, h: tall };

  {
    const region = new Region(parent, 'osc', 'osc_pw', osc);
    const fill = h('path', { class: 'fill' }, region.el);
    const now = h('path', { class: 'live' }, region.el);
    const params = ['osc_saw', 'osc_pulse', 'osc_pw', 'osc_sub', 'osc_shape', 'osc_noise', 'osc_tone'];
    const points = (read: typeof still) => {
      const wave = oscillator(read);
      return trace(osc.x, top, osc.w, tall, 320, (t, i) => wave(t * 3.9999, i));
    };
    redraw(params, () => attr(fill, { d: closed(points(still), base) }));
    animate('synth', () => attr(now, { d: moves(params) ? line(points(moving)) : '' }));
    const hit = h('rect', { class: 'hit', x: osc.x, y: osc.y, width: osc.w, height: osc.h }, region.el);
    dragPair(hit, 'osc_pw', 'osc_pulse', osc);
  }
  {
    const region = new Region(parent, 'filter', 'lp_cut', filter);
    const fill = h('path', { class: 'fill' }, region.el);
    const now = h('path', { class: 'live' }, region.el);
    const cut = handle(region.el);
    const low = handle(region.el);
    const params = ['lp_cut', 'lp_res', 'hp_cut', 'lp_slope'];
    const points = (read: typeof still) => {
      const db = filterResponse(read);
      return trace(filter.x, top, filter.w, tall, 190, (t) => heightOfDb(db(hzAt(t))));
    };
    redraw(params, () => {
      attr(fill, { d: closed(points(still), base) });
      const db = filterResponse(still);
      const put = (e: Element, hz: number) => putHandle(e, filter.x + filter.w * clamp(atHz(hz), 0.03, 0.97), base - tall * clamp(heightOfDb(db(hz)), 0.04, 0.96));
      put(cut, value('lp_cut'));
      put(low, Math.max(20, value('hp_cut')));
    });
    animate('synth', () => attr(now, { d: moves(params) ? line(points(moving)) : '' }));
    const hit = h('rect', { class: 'hit', x: filter.x, y: filter.y, width: filter.w, height: filter.h }, region.el);
    dragPair(hit, 'lp_cut', 'lp_res', filter);
    const lowHit = h('rect', { class: 'hit', width: 44, height: 44 }, region.el);
    const place = () => attr(lowHit, { x: Number(low.getAttribute('x')) - 12, y: Number(low.getAttribute('y')) - 12 });
    onParam(params, place);
    place();
    dragPair(lowHit, 'hp_cut', null, filter);
  }
  {
    const el = h('g', { class: 'region hue-env' }, parent);
    envPicture(el, 1, env, 'synth', false);
    on('armed', () => el.classList.toggle('untouched', !!state.armed));
  }
}

const moves = (params: string[]) => state.meters.voices > 0 && state.routes.some((r) => !r.bypassed && params.includes(r.to));

//------------------------------------------------------------------------------
// Envelopes, on the synth page and larger on the mod page

export function envPicture(parent: SVGGElement, n: number, box: Box, page: string, large: boolean, shown: () => boolean = () => true): void {
  const id = (part: string) => `env${n}_${part}`;
  const all = ['a', 'd', 's', 'r', 'ac', 'dc', 'rc'].map(id);
  const fill = h('path', { class: 'fill' }, parent);
  const cursor = h('rect', { class: 'accent inert', width: 3 }, parent);
  const corners = [
    { mark: handle(parent), across: id('a'), up: null as string | null },
    { mark: handle(parent), across: id('d'), up: id('s') },
    { mark: handle(parent), across: id('r'), up: null },
  ];
  const X = (t: number) => box.x + box.w * t;
  const Y = (v: number) => box.y + box.h * (1 - v);

  const spots = () => {
    const e = envStages(n);
    return [
      [X(e.a), Y(1) + 10],
      [X(e.d), clamp(Y(e.sus), box.y + 10, box.y + box.h - 10)],
      [X(e.r), Y(0) - 10],
    ];
  };
  const hits: SVGRectElement[] = [];

  // The curve of each stage: drag the middle of it up or down.
  const bends = [
    { param: id('ac'), sign: 1 },
    { param: id('dc'), sign: -1 },
    { param: id('rc'), sign: -1 },
  ].map(({ param, sign }) => {
    const hit = h('rect', { class: 'hit', y: box.y, height: box.h }, parent);
    let v = 0;
    onDrag(
      hit,
      () => {
        v = norm(param);
        begin(param);
        return (d) => set(param, (v = clamp(v + (sign * d.dy) / 260)));
      },
      () => end(param),
    );
    hit.addEventListener('dblclick', () => reset(param));
    return hit;
  });

  for (const corner of corners) {
    const hit = h('rect', { class: 'hit', width: 56, height: 56 }, parent);
    hits.push(hit);
    dragPair(hit, corner.across, corner.up, { ...box, w: box.w * 0.25 });
  }

  redraw(all, () => {
    const points = trace(box.x, box.y, box.w, box.h, large ? 340 : 170, (t) => envAt(n, t));
    attr(fill, { d: closed(points, box.y + box.h) });
    spots().forEach(([x, y], i) => {
      putHandle(corners[i].mark, x, y);
      attr(hits[i], { x: x - 28, y: y - 28 });
    });
    const e = envStages(n);
    [
      [0, e.a],
      [e.a, e.d],
      [e.s, e.r],
    ].forEach(([a, b], i) => attr(bends[i], { x: X(a), width: Math.max(1, (b - a) * box.w) }));
  });
  animate(page, () => {
    const stage = state.meters.envStage[n - 1];
    const on = stage > 0 && shown();
    attr(cursor, { class: on ? 'accent inert' : 'hidden' });
    if (!on) return;
    const t = envPosition(n, stage, state.meters.envProgress[n - 1]);
    const v = Math.max(0.01, envAt(n, t));
    attr(cursor, { x: X(t), y: Y(v), height: box.h * v });
  });
}

//------------------------------------------------------------------------------
// FX: chorus, delay taps, reverb tail

export function fxHero(parent: SVGGElement): void {
  chorusPicture(parent, { x: kMargin, y: top, w: 400, h: tall });
  delayPicture(parent, { x: 560, y: top, w: 440, h: tall });
  reverbPicture(parent, { x: 1040, y: top, w: kRight - 1040, h: tall });
}

function chorusPicture(parent: Element, box: Box): void {
  const region = new Region(parent, 'osc', 'cho_mix', box);
  const back = h('path', { class: 'wash' }, region.el);
  const fill = h('path', { class: 'fill' }, region.el);
  const outline = h('path', { class: 'tint' }, region.el);
  const params = ['cho_mode', 'cho_rate', 'cho_depth', 'cho_mix'];
  let phase = 0;
  let then = performance.now();

  const draw = () => {
    const mode = Math.round(value('cho_mode'));
    const rate = [0, 0.513, 0.863, 9.75, value('cho_rate')][mode];
    const depth = [0.3, 0.45, 0.45, 0.12, norm('cho_depth')][mode];
    const now = performance.now();
    if (mode) phase += Math.min(0.1, (now - then) / 1000) * Math.min(rate, 2.5);
    then = now;
    const cycles = mode ? 1.2 + 1.1 * Math.log2(1 + rate) : 1.5;
    const size = 0.3 + 0.4 * norm('cho_mix');
    // Left and right swing against each other, like the two delay lines.
    const side = (sign: number) =>
      trace(box.x, box.y, box.w, box.h, 100, (t) => size + sign * depth * 0.42 * Math.sin(2 * Math.PI * (t * cycles - phase)) * Math.min(1, size + 0.3));
    attr(back, { d: mode ? closed(side(-1), base) : '' });
    attr(fill, { d: mode ? closed(side(1), base) : '' });
    attr(outline, { d: mode ? '' : closed(side(1), base) });
  };
  redraw(params, draw);
  animate('fx', draw);
  const hit = h('rect', { class: 'hit', x: box.x, y: box.y, width: box.w, height: box.h }, region.el);
  dragPair(hit, null, 'cho_mix', box);
}

function delayPicture(parent: Element, box: Box): void {
  const region = new Region(parent, 'filter', 'dly_fbk', box);
  const taps = Array.from({ length: 12 }, () => h('path', {}, region.el));
  const params = ['dly_on', 'dly_sync', 'dly_time', 'dly_div', 'dly_fbk', 'dly_mix', 'dly_ping', 'dly_diff'];
  redraw(params, () => {
    const isActive = isOn('dly_on');
    const time = isOn('dly_sync') ? 1 - norm('dly_div') : norm('dly_time');
    const pitch = lerp(34, 170, time);
    const width = lerp(18, 30, norm('dly_diff'));
    const middle = box.y + box.h / 2;
    const ping = isOn('dly_ping');
    taps.forEach((tap, k) => {
      const x = box.x + k * pitch;
      const level = k ? Math.sqrt(norm('dly_mix')) * norm('dly_fbk') ** (0.75 * (k - 1)) : 1;
      if (x + width > box.x + box.w || level < 0.02) return attr(tap, { d: '' });
      const half = (level * box.h) / 2;
      const up = !ping || !k || k % 2 === 1 ? half : 3;
      const down = !ping || !k || k % 2 === 0 ? half : 3;
      attr(tap, { class: isActive ? (k ? 'fill' : 'wash') : 'tint', d: `M${x},${middle - up}h${width}v${up + down}h${-width}Z` });
    });
  });
  const hit = h('rect', { class: 'hit', x: box.x, y: box.y, width: box.w, height: box.h }, region.el);
  let n = [0, 0];
  let time = 'dly_time';
  onDrag(
    hit,
    () => {
      time = isOn('dly_sync') ? 'dly_div' : 'dly_time';
      n = [norm(time), norm('dly_fbk')];
      begin(time);
      begin('dly_fbk');
      return (d) => {
        // Divisions run slow to fast, so the drag is turned round to follow the taps.
        n = [clamp(n[0] + (time === 'dly_div' ? -d.dx : d.dx) / box.w), clamp(n[1] + d.dy / box.h)];
        set(time, n[0]);
        set('dly_fbk', n[1]);
      };
    },
    () => {
      end(time);
      end('dly_fbk');
    },
  );
}

function reverbPicture(parent: Element, box: Box): void {
  const region = new Region(parent, 'env', 'rev_mix', box);
  const fill = h('path', {}, region.el);
  const count = 44;
  const pitch = box.w / count;
  redraw(['rev_on', 'rev_decay', 'rev_size', 'rev_mix', 'rev_pre', 'rev_damp'], () => {
    const start = Math.round(norm('rev_pre') * 10);
    const fall = lerp(16, 1.1, norm('rev_decay'));
    const loud = 0.25 + 0.75 * norm('rev_mix');
    const rough = lerp(0.5, 0.12, norm('rev_size'));
    let d = '';
    for (let i = start; i < count; i++) {
      const t = (i - start) / count;
      const jitter = Math.abs(Math.sin(i * 12.9898) * 43758.5453) % 1;
      const level = loud * Math.exp(-fall * t) * (1 - rough * jitter);
      const size = Math.max(3, level * box.h);
      d += `M${box.x + i * pitch},${base - size}h${pitch - 3}v${size}h${-(pitch - 3)}Z`;
    }
    attr(fill, { d, class: isOn('rev_on') ? 'fill' : 'wash' });
  });
  const hit = h('rect', { class: 'hit', x: box.x, y: box.y, width: box.w, height: box.h }, region.el);
  dragPair(hit, 'rev_decay', 'rev_mix', box);
}

//------------------------------------------------------------------------------
// Play: the arp pattern. Paint across it to set how hard each step plays.

export function arpHero(parent: SVGGElement): void {
  const el = h('g', { class: 'hue-you' }, parent);
  const pitch = (kRight - kMargin + 10) / 16;
  const width = pitch - 10;
  const bars = Array.from({ length: 16 }, (_, i) => {
    const x = kMargin + i * pitch;
    h('rect', { class: 'tint', x: x + 1.5, y: top, width: width - 3, height: tall }, el);
    return { x, fill: h('rect', { x, width }, el), number: text(String(i + 1), x + width / 2, base - 30, 'small', el) };
  });
  const draw = () => {
    const steps = value('arp_steps');
    bars.forEach((bar, i) => {
      const level = norm(`arp_s${i + 1}`);
      const size = Math.max(3, level * tall);
      const playing = state.meters.arpStep === i;
      attr(bar.fill, { y: base - size, height: size, class: i >= steps ? 'hidden' : playing ? 'accent' : isOn('arp_on') ? 'fill' : 'wash' });
      attr(bar.number, { class: `t-small ${size > 50 && i < steps && isOn('arp_on') ? 'over' : 'quiet'}` });
    });
  };
  redraw(['arp_on', 'arp_steps', ...bars.map((_, i) => `arp_s${i + 1}`)], draw);
  animate('play', draw);

  const hit = h('rect', { class: 'hit', x: kMargin, y: top, width: kRight - kMargin, height: tall }, el);
  const touched = new Set<string>();
  const paint = (x: number, y: number) => {
    const id = `arp_s${clamp(Math.floor((x - kMargin) / pitch), 0, 15) + 1}`;
    if (!touched.has(id)) {
      touched.add(id);
      begin(id);
    }
    const v = clamp((base - y) / tall);
    set(id, v > 0.96 ? 1 : v < 0.04 ? 0 : v);
  };
  onDrag(
    hit,
    (x, y) => {
      paint(x, y);
      return (d) => paint(d.x, d.y);
    },
    () => {
      touched.forEach(end);
      touched.clear();
      commit();
    },
  );
}

/** A label for a parameter that still makes sense away from its own page. */
export function fullLabel(id: string): string {
  const prefix: Record<string, string> = { cho: 'cho ', dly: 'dly ', rev: 'rev ', arp: 'arp ' };
  return (prefix[id.slice(0, 3)] ?? '') + info(id).label;
}
