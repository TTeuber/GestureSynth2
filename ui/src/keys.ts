import { onDrag } from './drag';
import { bands, kMargin, kRight } from './layout';
import { clamp, noteName, sourceIndex } from './maths';
import { on, send, state } from './state';
import { attr, h, setText, text } from './svg';

// Keys that play like an MPE controller: where you press sets how hard, sliding
// sideways bends the note, sliding up adds pressure and slide.

const { y: top, h: tall } = bands.keys;
const x0 = 216;
const whites = 29; // four octaves and a note
const pitch = (kRight - x0 + 3) / whites;
const white = [0, 2, 4, 5, 7, 9, 11];

export function keyboard(parent: SVGGElement): void {
  let low = 36;
  const el = h('g', { class: 'hue-you' }, parent);

  // Mod wheel
  const wheelIndex = sourceIndex.get('wheel')!;
  h('rect', { class: 'tint', x: kMargin + 1.5, y: top + 1.5, width: 37, height: tall - 3 }, el);
  const wheel = h('rect', { class: 'fill', x: kMargin, width: 40 }, el);
  const wheelHit = h('rect', { class: 'hit', x: kMargin - 8, y: top - 6, width: 56, height: tall + 12 }, el);
  h('title', {}, wheelHit).textContent = 'mod wheel';
  let wheelValue = 0;
  onDrag(wheelHit, () => {
    wheelValue = state.meters.sources[wheelIndex];
    return (d) => {
      wheelValue = clamp(wheelValue + d.dy / tall);
      send({ t: 'wheel', v: wheelValue });
    };
  });

  // Octave
  const label = text('', 188, top + tall / 2, 'small', el, { class: 'quiet' });
  const octave = (d: string, y: number, by: number, name: string) => {
    const g = h('g', { class: 'glyph-button', role: 'button', 'aria-label': name }, el);
    h('path', { class: 'solid', d }, g);
    h('rect', { class: 'hit', x: 164, y, width: 48, height: 36 }, g).addEventListener('pointerdown', () => {
      low = clamp(low + by, 0, 72);
      setText(label, noteName(low));
    });
  };
  octave(`M174,${top + 22}h28l-14,-20Z`, top - 6, 12, 'octave up');
  octave(`M174,${top + tall - 22}h28l-14,20Z`, top + tall - 30, -12, 'octave down');
  setText(label, noteName(low));

  const keys: Array<{ offset: number; e: SVGRectElement; sharp: boolean }> = [];
  for (let i = 0; i < whites; i++)
    keys.push({ offset: Math.floor(i / 7) * 12 + white[i % 7], sharp: false, e: h('rect', { x: x0 + i * pitch, y: top, width: pitch - 3, height: tall }, el) });
  for (let i = 0; i < whites - 1; i++)
    if (![2, 6].includes(i % 7))
      keys.push({ offset: Math.floor(i / 7) * 12 + white[i % 7] + 1, sharp: true, e: h('rect', { x: x0 + (i + 1) * pitch - 16, y: top, width: 29, height: tall * 0.6 }, el) });

  const draw = () => {
    const turned = Math.max(3, state.meters.sources[wheelIndex] * tall);
    attr(wheel, { y: top + tall - turned, height: turned });
    for (const k of keys) {
      const n = low + k.offset;
      const isDown = ((state.meters.notes[n >> 5] >>> (n & 31)) & 1) === 1;
      attr(k.e, { class: isDown ? 'fill' : k.sharp ? 'key sharp' : 'key' });
    }
  };
  on('meters', draw);
  draw();

  const noteAt = (x: number, y: number): number => {
    const sharp = y < top + tall * 0.6 ? keys.find((k) => k.sharp && x >= Number(k.e.getAttribute('x')) && x < Number(k.e.getAttribute('x')) + 29) : undefined;
    return low + (sharp ?? keys[clamp(Math.floor((x - x0) / pitch), 0, whites - 1)]).offset;
  };

  const hit = h('rect', { class: 'hit', x: x0, y: top, width: kRight - x0, height: tall }, el);
  let note = -1;
  onDrag(
    hit,
    (x, y, e) => {
      const n = (note = noteAt(x, y));
      const start = { x, y };
      send({ t: 'note', n, v: clamp(0.35 + (0.65 * (y - top)) / tall), on: true });
      const glissando = e.altKey;
      return (d) => {
        if (glissando) {
          const next = noteAt(d.x, clamp(d.y, top, top + tall - 1));
          if (next === note) return;
          send({ t: 'note', n: next, v: 0.8, on: true });
          send({ t: 'note', n: note, v: 0, on: false });
          note = next;
          return;
        }
        // A semitone per key width, with a little slack so a plain press stays in tune.
        const across = d.x - start.x;
        const slack = 14;
        const bend = Math.abs(across) < slack ? 0 : ((across - Math.sign(across) * slack) / pitch) * (12 / 7);
        const up = clamp((start.y - d.y - 6) / 160);
        send({ t: 'expr', n, bend, press: up, slide: up });
      };
    },
    () => send({ t: 'note', n: note, v: 0, on: false }),
  );
}

/** Two rows of the computer keyboard as notes, for the standalone app. */
export function typingKeys(): void {
  const row = 'awsedftgyhujkolp;';
  let base = 60;
  const down = new Map<string, number>();
  window.addEventListener('keydown', (e) => {
    if (e.repeat || e.metaKey || e.ctrlKey || e.altKey || isTyping(e)) return;
    const key = e.key.toLowerCase();
    if (key === 'z' || key === 'x') base = clamp(base + (key === 'x' ? 12 : -12), 12, 96);
    const i = row.indexOf(key);
    if (i < 0 || down.has(key)) return;
    down.set(key, base + i);
    send({ t: 'note', n: base + i, v: 0.8, on: true });
  });
  const up = (key: string) => {
    const n = down.get(key);
    if (n === undefined) return;
    down.delete(key);
    send({ t: 'note', n, v: 0, on: false });
  };
  window.addEventListener('keyup', (e) => up(e.key.toLowerCase()));
  window.addEventListener('blur', () => [...down.keys()].forEach(up));
}

const isTyping = (e: KeyboardEvent) => e.target instanceof HTMLInputElement || !!document.querySelector('.typing');
