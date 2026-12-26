import './style.css';
import { pluginBackend } from './backend';
import { buildRows } from './build';
import { WordRow } from './controls';
import { arpHero, fxHero, synthHero } from './heroes';
import { keyboard, typingKeys } from './keys';
import { bands, kMargin, kWidth, pages } from './layout';
import * as menus from './menus';
import { modPage } from './modpage';
import { sourceStrip } from './sources';
import { arm, connect, on, send, showPage, state, type Backend } from './state';
import { attr, h, setRoot, text } from './svg';
import { applyTheme } from './themes';

const order = ['synth', 'mod', 'fx', 'play'];
const heroes: Record<string, (parent: SVGGElement) => void> = { synth: synthHero, fx: fxHero, play: arpHero };

async function start(backend: Backend): Promise<void> {
  const settings = await connect(backend);
  menus.view.theme = applyTheme(settings.theme);
  await document.fonts.load('500 40px Geist'); // the layout measures words

  const root = h('svg', { preserveAspectRatio: 'xMidYMid meet' }, document.body);
  setRoot(root);
  const field = h('rect', { class: 'hit', x: 0, y: 0, width: kWidth, height: 1400 }, root);
  field.addEventListener('pointerdown', () => arm(null));
  field.addEventListener('contextmenu', (e) => e.preventDefault());

  const body = h('g', {}, root);
  const overlay = h('g', {}, root);
  menus.setOverlay(overlay);

  // Pages, all built once and shown one at a time
  const built = new Map<string, SVGGElement>();
  for (const id of order) {
    const page = h('g', { 'data-page': id }, body);
    built.set(id, page);
    heroes[id]?.(page);
    if (id === 'mod') modPage(page);
    buildRows(page, pages.find((p) => p.id === id)?.rows ?? []);
  }

  const threads = h('g', {}, root);
  root.insertBefore(threads, overlay);
  sourceStrip(h('g', {}, body), threads);
  const keys = h('g', {}, body);
  keyboard(keys);

  topBand(body, built);
  resizeCorner(body);

  const setKeys = (show: boolean, tell = true) => {
    menus.view.keys = show;
    const height = show ? bands.heightWithKeys : bands.heightWithoutKeys;
    attr(root, { viewBox: `0 0 ${kWidth} ${height}` });
    keys.classList.toggle('hidden', !show);
    if (!tell) return;
    send({ t: 'setting', key: 'keys', value: show });
    send({ t: 'size', units: height });
  };
  menus.view.setKeys = setKeys;
  setKeys(settings.keys, false);

  on('armed', () => body.classList.toggle('armed', !!state.armed));
  window.addEventListener('contextmenu', (e) => e.preventDefault());
  window.addEventListener('keydown', shortcuts);
  if (state.standalone) typingKeys();

  // Shown once the first frame is drawn. A window behind another gets no frames, so
  // do not wait for one for ever.
  await Promise.race([
    new Promise((drawn) => requestAnimationFrame(() => requestAnimationFrame(drawn))),
    new Promise((late) => setTimeout(late, 250)),
  ]);
  send({ t: 'painted' });
}

function topBand(parent: SVGGElement, built: Map<string, SVGGElement>): void {
  const band = h('g', {}, parent);
  h('rect', { x: 0, y: 0, width: kWidth, height: bands.top.h, style: 'fill:var(--surface)' }, band);
  text('gesture synth 2', kMargin, 60, 'label', band, { class: 'left' });
  const words = new WordRow(band, 500, 60);
  const tabs = order.map((id) => ({ id, tab: words.add(id, () => showPage(id), 'label', 'tab') }));
  const show = () => {
    for (const { id, tab } of tabs) {
      tab.classList.toggle('on', state.page === id);
      built.get(id)!.classList.toggle('hidden', state.page !== id);
    }
  };
  on('page', show);
  show();
  menus.presetName(band);

  // Output level: two thin lines in the margin, with a mark that stays lit after a clip.
  const levels = [1524, 1536].map((x) => ({
    track: h('rect', { class: 'track', x, y: 30, width: 6, height: 60 }, band),
    level: h('rect', { class: 'handle', x, width: 6 }, band),
    held: 0,
  }));
  const clip = h('rect', { class: 'hidden', x: 1524, y: 18, width: 18, height: 6 }, band);
  let clipped = 0;
  on('meters', () => {
    levels.forEach((l, i) => {
      l.held = Math.max(state.meters.peak[i], l.held * 0.93);
      const size = 60 * Math.min(1, Math.max(0, 1 + Math.log10(Math.max(1e-3, l.held)) / 2.4));
      attr(l.level, { y: 90 - size, height: size });
    });
    clipped = Math.max(...state.meters.peak) >= 0.999 ? 60 : Math.max(0, clipped - 1);
    attr(clip, { class: clipped ? 'accent' : 'hidden' });
  });
}

/** The window has no frame to pull on, so the page offers a corner. */
function resizeCorner(parent: SVGGElement): void {
  const corner = h('g', { class: 'corner' }, parent);
  const mark = h('path', { class: 'pen' }, corner);
  const hit = h('rect', { class: 'hit', width: 50, height: 50 }, corner);
  const place = () => {
    const height = menus.view.keys ? bands.heightWithKeys : bands.heightWithoutKeys;
    attr(mark, { d: `M${kWidth - 34},${height - 12}L${kWidth - 12},${height - 34}M${kWidth - 22},${height - 12}L${kWidth - 12},${height - 22}` });
    attr(hit, { x: kWidth - 50, y: height - 50 });
  };
  place();
  window.addEventListener('resize', place);
  hit.addEventListener('pointerdown', (e) => {
    hit.setPointerCapture(e.pointerId);
    const start = { x: e.screenX, y: e.screenY, w: window.innerWidth };
    let last = 0;
    const move = (m: PointerEvent) => {
      const units = menus.view.keys ? bands.heightWithKeys : bands.heightWithoutKeys;
      const width = Math.round(start.w + Math.max(m.screenX - start.x, ((m.screenY - start.y) * kWidth) / units));
      if (width === last) return;
      last = width;
      send({ t: 'size', units, width });
    };
    hit.addEventListener('pointermove', move);
    hit.addEventListener('pointerup', () => hit.removeEventListener('pointermove', move), { once: true });
  });
}

function shortcuts(e: KeyboardEvent): void {
  if (e.key === 'Escape') {
    if (menus.isOpen()) menus.close();
    else arm(null);
  } else if ((e.metaKey || e.ctrlKey) && e.key.toLowerCase() === 'z') {
    send({ t: e.shiftKey ? 'redo' : 'undo' });
  } else if ((e.metaKey || e.ctrlKey) && e.key.toLowerCase() === 's') {
    menus.openSave();
  } else return;
  e.preventDefault();
}

const plugin = pluginBackend();
if (plugin) void start(plugin);
// Outside the plugin, `npm run dev` runs the page against a stand-in for the synth.
else if (import.meta.env.DEV || import.meta.env.MODE === 'demo') void import('./dev/mock').then((m) => start(m.mockBackend()));
else document.body.textContent = 'This page runs inside Gesture Synth 2.';

