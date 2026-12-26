import { glyphButton } from './controls';
import { fullLabel } from './heroes';
import { bands, kMargin, kRight, kWidth } from './layout';
import { format, type Hue, type Route, sourceIndex, sources } from './maths';
import { call, commit, editRoute, info, norm, on, reset, send, setMacroName, setRoutes, sourceName, state } from './state';
import { attr, h, setText, text, toClient } from './svg';
import { applyTheme, hex, themes } from './themes';

// Everything that opens on top of the page: one tint, no border, a scrim behind.

interface Box {
  x: number;
  y: number;
  w: number;
  h: number;
}

let layer: SVGGElement;
let closing: (() => void) | null = null;
export const isOpen = () => closing !== null;
export function close(): void {
  const done = closing;
  closing = null;
  layer.replaceChildren();
  document.querySelectorAll('.field').forEach((e) => e.remove());
  done?.();
}
export function setOverlay(l: SVGGElement): void {
  layer = l;
}

function openSheet(box: Box, hue: Hue, build: (g: SVGGElement) => void, scrim = true, done: () => void = () => {}): void {
  close();
  const back = h('rect', { class: scrim ? 'scrim' : 'hit', x: 0, y: 0, width: kWidth, height: 1400 }, layer);
  back.addEventListener('pointerdown', () => close());
  back.addEventListener('contextmenu', (e) => {
    e.preventDefault();
    close();
  });
  const g = h('g', { class: `hue-${hue}` }, layer);
  h('rect', { class: 'sheet', x: box.x, y: box.y, width: box.w, height: box.h }, g);
  closing = done;
  build(g);
}

/** A word that does something. x is its left edge, or its right edge with `right`. */
function item(parent: Element, word: string, x: number, y: number, press: () => void, o: { w?: number; right?: boolean; size?: 'label' | 'small'; cls?: string } = {}): SVGGElement {
  const g = h('g', { class: `item ${o.cls ?? ''}`, role: 'button', 'aria-label': word }, parent);
  const t = text(word, x, y, o.size ?? 'label', g, { class: o.right ? 'right' : 'left' });
  const length = t.getComputedTextLength();
  const w = o.w ?? length;
  const left = o.right ? x - w : x;
  h('rect', { class: 'mark', x: o.right ? x - length : x, y: y + 24, width: length, height: 3 }, g);
  const hit = h('rect', { class: 'hit', x: left - 10, y: y - 26, width: w + 20, height: 56 }, g);
  hit.addEventListener('click', press);
  return g;
}

/** A text field laid over the page. HTML, so that paste and accents work. */
function field(box: Box, value: string, placeholder: string, enter: (text: string) => void): HTMLInputElement {
  const input = document.createElement('input');
  const [x, y, scale] = toClient(box.x, box.y);
  Object.assign(input, { className: 'field', value, placeholder, maxLength: 32, spellcheck: false });
  Object.assign(input.style, { left: `${x}px`, top: `${y}px`, width: `${box.w * scale}px`, height: `${box.h * scale}px`, fontSize: `${40 * scale}px` });
  input.addEventListener('keydown', (e) => {
    e.stopPropagation();
    if (e.key === 'Enter') enter(input.value.trim());
    if (e.key === 'Escape') close();
  });
  document.body.append(input);
  setTimeout(() => {
    input.focus();
    input.select();
  });
  return input;
}

//------------------------------------------------------------------------------
// Right-click on a control

export function openControlMenu(param: string, hue: Hue, near: Box): void {
  const routes = state.routes.filter((r) => r.to === param);
  const w = 700;
  const tall = 90 + Math.max(1, routes.length) * 60;
  const box = { x: Math.min(Math.max(near.x, 40), kWidth - w - 40), y: Math.min(near.y + near.h + 20, 1180 - tall), w, h: tall };
  if (near.y - tall - 20 > 120 && near.y + near.h + tall > 1180) box.y = near.y - tall - 20;
  openSheet(
    box,
    hue,
    (g) => {
      const name = text(info(param).name.toLowerCase(), box.x + 30, box.y + 45, 'small', g, { class: 'left' });
      text(format(info(param), norm(param)), box.x + 50 + name.getComputedTextLength(), box.y + 45, 'small', g, { class: 'left quiet' });
      item(g, 'reset', box.x + w - 30, box.y + 45, () => (reset(param), close()), { right: true, size: 'small' });
      routes.forEach((r, i) => routeLine(g, r, box, box.y + 105 + i * 60, () => openControlMenu(param, hue, near)));
      if (!routes.length) text(info(param).mod ? 'drag a source here to move it' : 'set by hand: sources cannot move this one', box.x + 30, box.y + 105, 'small', g, { class: 'left quiet' });
    },
    false,
  );
}

function routeLine(g: Element, route: Route, box: Box, y: number, again: () => void): void {
  const s = sources[sourceIndex.get(route.from)!];
  const line = h('g', { class: `hue-${s.hue}` }, g);
  h('rect', { class: 'fill', x: box.x + 30, y: y - 10, width: 20, height: 20 }, line);
  const name = text(sourceName(s.id), box.x + 66, y, 'small', line, { class: 'left' });
  text(String(Math.round(route.depth * 100)), box.x + 82 + name.getComputedTextLength(), y, 'small', line, { class: 'left quiet' });
  // Edits replace the route object, so find it again by what it connects.
  const now = () => state.routes.find((r) => r.from === route.from && r.to === route.to)!;
  const act = (f: () => void) => () => {
    f();
    commit();
    again();
  };
  item(line, 'remove', box.x + box.w - 30, y, act(() => setRoutes(state.routes.filter((r) => r !== now()))), { right: true, size: 'small' });
  item(line, route.bypassed ? 'bypassed' : 'bypass', box.x + box.w - 160, y, act(() => editRoute(now(), { bypassed: !route.bypassed })), { right: true, size: 'small', cls: route.bypassed ? 'on' : '' });
  item(line, route.bipolar ? 'both ways' : 'one way', box.x + box.w - 310, y, act(() => editRoute(now(), { bipolar: !route.bipolar })), { right: true, size: 'small' });
}

export function openRouteMenu(route: Route, near: Box): void {
  const box = { x: Math.min(near.x, kRight - 760), y: near.y + near.h + 12, w: 760, h: 130 };
  openSheet(
    box,
    'you',
    (g) => {
      text(`${sourceName(route.from)} to ${fullLabel(route.to)}`, box.x + 30, box.y + 40, 'small', g, { class: 'left quiet' });
      routeLine(g, route, box, box.y + 90, () => {
        const next = state.routes.find((r) => r.from === route.from && r.to === route.to);
        if (next) openRouteMenu(next, near);
        else close();
      });
    },
    false,
  );
}

export function openMacroName(i: number): void {
  const box = { x: 500, y: 460, w: 600, h: 200 };
  openSheet(box, 'you', (g) => {
    text(`name for macro ${i + 1}`, box.x + 40, box.y + 50, 'small', g, { class: 'left quiet' });
    field({ x: box.x + 40, y: box.y + 90, w: 520, h: 70 }, state.macros[i], `macro ${i + 1}`, (name) => {
      close();
      setMacroName(i, name.toLowerCase().slice(0, 12));
    });
  });
}

//------------------------------------------------------------------------------
// Presets

const kCategories = ['bass', 'leads', 'keys', 'plucks', 'pads', 'arps', 'gestures', 'fx', 'templates'];
let category = 'all';

export function openPresets(): void {
  const box = { x: kMargin, y: 160, w: kRight - kMargin, h: 850 };
  let first = 0; // the first row on show
  const columns = 3;
  const perColumn = 10;

  openSheet(box, 'filter', (g) => {
    const side = h('g', {}, g);
    const list = h('g', {}, g);
    const foot = h('g', {}, g);

    const matches = () => state.presets.filter((p) => category === 'all' || (category === 'yours' ? !p.factory : p.category === category));
    const draw = () => {
      side.replaceChildren();
      const found = new Set(state.presets.map((p) => p.category));
      const extra = [...found].filter((c) => !kCategories.includes(c)).sort();
      const names = ['all', ...(state.presets.some((p) => !p.factory) ? ['yours'] : []), ...kCategories.filter((c) => found.has(c)), ...extra].slice(0, 12);
      names.forEach((name, i) =>
        item(side, name, box.x + 40, box.y + 55 + i * 66, () => {
          category = name;
          first = 0;
          draw();
        }, { w: 210, cls: name === category ? 'nav on' : 'nav' }),
      );

      list.replaceChildren();
      const shown = matches();
      const last = Math.max(0, Math.ceil(shown.length / columns) - perColumn);
      first = Math.min(first, last);
      shown.slice(first * columns, (first + perColumn) * columns).forEach((p, i) => {
        const x = box.x + 330 + (i % columns) * 345;
        const y = box.y + 55 + Math.floor(i / columns) * 66;
        const name = p.name.length > 15 ? `${p.name.slice(0, 14)}.` : p.name;
        item(list, name.toLowerCase(), x, y, () => {
          send({ t: 'load', id: p.id });
          close();
        }, { w: 310, cls: p.id === state.preset.id ? 'on' : '' });
      });
      if (!shown.length) text('nothing here yet', box.x + 330, box.y + 55, 'label', list, { class: 'left quiet' });
      if (last > 0) {
        const track = perColumn * 66 - 20;
        h('rect', { class: 'track', x: box.x + box.w - 20, y: box.y + 35, width: 6, height: track }, list);
        h('rect', { class: 'handle', x: box.x + box.w - 20, y: box.y + 35 + (track * first) / (last + perColumn), width: 6, height: (track * perColumn) / (last + perColumn) }, list);
      }

      foot.replaceChildren();
      const y = box.y + box.h - 50;
      let x = box.x + 330;
      const add = (word: string, press: () => void) => {
        const g = item(foot, word, x, y, press, { size: 'small' });
        x += (g.firstElementChild as SVGTextElement).getComputedTextLength() + 50;
      };
      add('save as', openSave);
      const mine = state.presets.find((p) => p.id === state.preset.id && !p.factory);
      if (mine) add(`delete ${mine.name.toLowerCase()}`, () => void call('deletePreset', mine.id).then(openPresets));
      add('open preset folder', () => void call('openPresetFolder'));
      add('reread folder', () => void call('refreshPresets').then((fresh: any) => {
        state.presets = fresh;
        draw();
      }));
    };
    draw();
    g.addEventListener('wheel', (e) => {
      e.preventDefault();
      const next = Math.max(0, first + Math.sign(e.deltaY));
      if (next !== first) {
        first = next;
        draw();
      }
    }, { passive: false });
  });
}

export function openSave(): void {
  const box = { x: 200, y: 360, w: 1200, h: 380 };
  const factory = state.presets.find((p) => p.id === state.preset.id)?.factory ?? true;
  let chosen = kCategories.includes(state.preset.category) && state.preset.category !== 'templates' ? state.preset.category : 'keys';
  openSheet(box, 'filter', (g) => {
    text('save preset', box.x + 40, box.y + 50, 'small', g, { class: 'left quiet' });
    const save = (name: string) => {
      if (!name) return;
      void call('savePreset', { name, category: chosen });
      close();
    };
    const input = field({ x: box.x + 40, y: box.y + 85, w: 1120, h: 70 }, state.preset.name.toLowerCase() + (factory ? ' 2' : ''), 'name', save);
    const words = h('g', {}, g);
    const draw = () => {
      words.replaceChildren();
      let x = box.x + 40;
      const y = box.y + 215;
      for (const c of kCategories.slice(0, 8)) {
        const e = item(words, c, x, y, () => {
          chosen = c;
          draw();
          input.focus();
        }, { cls: c === chosen ? 'on' : '' });
        x += (e.firstElementChild as SVGTextElement).getComputedTextLength() + 44;
      }
    };
    draw();
    item(g, 'save', box.x + box.w - 40, box.y + box.h - 60, () => save(input.value.trim()), { right: true, cls: 'on' });
    item(g, 'cancel', box.x + 40, box.y + box.h - 60, close);
  });
}

//------------------------------------------------------------------------------
// The menu

export const view = { theme: 'sixty', keys: true, setKeys: (_: boolean) => {} };

export function openMenu(): void {
  const box = { x: 760, y: 140, w: 720, h: 590 };
  openSheet(box, 'you', (g) => {
    const left = box.x + 40;
    const right = box.x + 400;
    text('look', left, box.y + 45, 'small', g, { class: 'left quiet' });
    themes.forEach((t, i) => {
      const y = box.y + 105 + i * 62;
      item(g, t.name, left, y, () => {
        view.theme = applyTheme(t.name);
        send({ t: 'setting', key: 'theme', value: t.name });
        openMenu();
      }, { w: 300, cls: t.name === view.theme ? 'on' : '' });
      Object.values(t.hues).forEach((angle, k) => h('rect', { x: left + 190 + k * 22, y: y - 10, width: 20, height: 20, style: `fill:${hex([...t.identity, angle])}`, class: 'inert' }, g));
    });

    text('size', left, box.y + 445, 'small', g, { class: 'left quiet' });
    [70, 85, 100, 125, 150].forEach((percent, i) =>
      item(g, String(percent), left + i * 72, box.y + 500, () => {
        send({ t: 'size', units: view.keys ? bands.heightWithKeys : bands.heightWithoutKeys, width: 11 * percent });
        close();
      }, { size: 'small' }),
    );

    const actions: Array<[string, () => void, boolean?]> = [
      ['undo', () => send({ t: 'undo' }), state.preset.undo],
      ['redo', () => send({ t: 'redo' }), state.preset.redo],
      [view.keys ? 'hide keys' : 'show keys', () => view.setKeys(!view.keys)],
      ['stop all notes', () => send({ t: 'panic' })],
      ['start from init', () => send({ t: 'load', id: 'factory/init' })],
    ];
    if (state.standalone) actions.push(['audio and midi', () => send({ t: 'audio' })]);
    actions.forEach(([word, press, able = true], i) =>
      item(g, word, right, box.y + 105 + i * 62, () => (close(), press()), { w: 280, cls: able ? '' : 'unable' }),
    );
    text(`version ${state.version}`, box.x + box.w - 40, box.y + box.h - 40, 'small', g, { class: 'right quiet' });
  });
}

//------------------------------------------------------------------------------
// The top band

export function presetName(parent: SVGGElement): void {
  const g = h('g', { class: 'hue-filter' }, parent);
  const y = 60;
  const triangle = (name: string, x: number, by: number) =>
    glyphButton(g, name, { x: x - 25, y: 25, w: 50, h: 70 }, [['solid', by < 0 ? `M${x + 10},${y - 14}v28l-22,-14Z` : `M${x - 10},${y - 14}v28l22,-14Z`]], () => send({ t: 'step', by }));
  triangle('previous preset', 990, -1);
  triangle('next preset', 1332, 1);
  const button = h('g', { class: 'item preset', role: 'button', 'aria-label': 'presets' }, g);
  const name = text('', 1161, y, 'label', button);
  const hit = h('rect', { class: 'hit', x: 1022, y: 20, width: 278, height: 80 }, button);
  hit.addEventListener('click', openPresets);
  const draw = () => {
    const full = (state.preset.name || 'untitled').toLowerCase();
    setText(name, full);
    let shown = full;
    while (name.getComputedTextLength() > 270 && shown.length > 4) setText(name, `${(shown = shown.slice(0, -1).trimEnd())}.`);
    attr(name, { class: `t-label ${state.preset.edited ? 'edited' : ''}` });
  };
  on('preset', draw);
  draw();

  glyphButton(parent, 'save', { x: 1372, y: 25, w: 50, h: 70 }, [['icon', `M1383,${y - 13}v26h28v-26M1397,${y - 18}v22m-9,-9l9,9l9,-9`]], openSave);
  glyphButton(parent, 'menu', { x: 1436, y: 25, w: 52, h: 70 }, [['icon', `M1448,${y - 11}h32m-32,11h32m-32,11h32`]], openMenu);
}
