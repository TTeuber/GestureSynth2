import type { Hue } from './maths';

// Where everything is. The page is 1600 units wide whatever size the window is, with
// 120-unit margins. To move, rename, add or remove a control, edit this file and
// nothing else; ui/test/layout.test.ts fails if a parameter ends up with no control.

export const kWidth = 1600;
export const kMargin = 120;
export const kRight = kWidth - kMargin;

/** Horizontal bands shared by every page. */
export const bands = {
  top: { y: 0, h: 120 },
  hero: { y: 160, h: 280 },
  words: 490, // centre line of the pickers
  row1: 560, // tiles
  row2: 785, // arcs, whose centre line is 90 lower
  strip: { y: 1036, h: 124 }, // modulation sources
  keys: { y: 1190, h: 110 },
  heightWithKeys: 1340,
  heightWithoutKeys: 1200,
};

type Common = {
  param: string;
  label?: string;
  hue?: Hue;
  /** While the switch `when` is on, show `to` instead. */
  swap?: { when: string; to: string };
  /** Grey unless `on` is set: a switch's id, or [choice id, the values that count]. */
  on?: string | [string, string[]];
};
export type Item =
  | (Common & { kind: 'tile'; x: number }) // x is the left edge, 120 wide
  | (Common & { kind: 'arc'; x: number }) // x is the centre
  | (Common & { kind: 'stepper'; x: number }) // x is the centre
  | (Common & { kind: 'pen'; x: number; w: number });

export type Word = { choice: string; on?: string } | { toggle: string; word?: string; hue?: Hue } | { gap: number };

export type Row =
  | { y: number; hue: Hue; items: Item[] } // y is the top of the row
  | { y: number; hue: Hue; x: number; gap?: number; words: Word[] }; // y is the centre line

export interface Page {
  id: string;
  rows: Row[];
  /** Parameters drawn by the page's hero instead of by a control. */
  hero: string[];
}

const { row1, row2, words } = bands;
const chorusOn: [string, string[]] = ['cho_mode', ['i', 'ii', 'i+ii', 'free']];
const chorusFree: [string, string[]] = ['cho_mode', ['free']];

export const pages: Page[] = [
  {
    id: 'synth',
    hero: [],
    rows: [
      { y: words, hue: 'osc', x: 120, words: [{ choice: 'osc_range' }] },
      { y: words, hue: 'filter', x: 820, words: [{ choice: 'lp_slope' }] },
      {
        y: words - 14,
        hue: 'env',
        items: [
          { kind: 'pen', param: 'env1_a', x: 1180, w: 60 },
          { kind: 'pen', param: 'env1_d', x: 1260, w: 60 },
          { kind: 'pen', param: 'env1_s', x: 1340, w: 60 },
          { kind: 'pen', param: 'env1_r', x: 1420, w: 60 },
        ],
      },
      {
        y: row1,
        hue: 'osc',
        items: [
          { kind: 'tile', param: 'osc_saw', x: 120 },
          { kind: 'tile', param: 'osc_pulse', x: 280 },
          { kind: 'tile', param: 'osc_sub', x: 440 },
          { kind: 'tile', param: 'osc_noise', x: 600 },
          { kind: 'tile', param: 'lp_cut', x: 820, hue: 'filter' },
          { kind: 'tile', param: 'lp_res', x: 980, hue: 'filter' },
          { kind: 'tile', param: 'vib_depth', x: 1200, hue: 'lfo' },
          { kind: 'tile', param: 'amp_level', x: 1360, hue: 'env' },
        ],
      },
      {
        y: row2,
        hue: 'osc',
        items: [
          { kind: 'arc', param: 'osc_tune', x: 180 },
          { kind: 'arc', param: 'osc_pw', x: 340 },
          { kind: 'arc', param: 'osc_shape', x: 500 },
          { kind: 'arc', param: 'osc_tone', x: 660 },
          { kind: 'arc', param: 'hp_cut', x: 880, hue: 'filter' },
          { kind: 'arc', param: 'lp_drive', x: 1040, hue: 'filter' },
          { kind: 'arc', param: 'vib_rate', x: 1260, hue: 'lfo' },
          { kind: 'arc', param: 'glide', x: 1420, hue: 'env' },
        ],
      },
    ],
  },
  {
    id: 'fx',
    hero: [],
    rows: [
      { y: words, hue: 'osc', x: 120, gap: 26, words: [{ choice: 'cho_mode' }] },
      { y: words, hue: 'filter', x: 560, words: [{ toggle: 'dly_on' }, { toggle: 'dly_sync' }, { toggle: 'dly_ping' }] },
      { y: words, hue: 'env', x: 1040, words: [{ toggle: 'rev_on' }] },
      {
        y: row1,
        hue: 'osc',
        items: [
          { kind: 'tile', param: 'cho_depth', x: 120, on: chorusFree },
          { kind: 'tile', param: 'cho_mix', x: 280, on: chorusOn },
          { kind: 'tile', param: 'dly_time', x: 560, hue: 'filter', swap: { when: 'dly_sync', to: 'dly_div' }, on: 'dly_on' },
          { kind: 'tile', param: 'dly_fbk', x: 700, hue: 'filter', on: 'dly_on' },
          { kind: 'tile', param: 'dly_mix', x: 840, hue: 'filter', on: 'dly_on' },
          { kind: 'tile', param: 'rev_decay', x: 1040, hue: 'env', on: 'rev_on' },
          { kind: 'tile', param: 'rev_size', x: 1200, hue: 'env', on: 'rev_on' },
          { kind: 'tile', param: 'rev_mix', x: 1360, hue: 'env', on: 'rev_on' },
        ],
      },
      {
        y: row2,
        hue: 'osc',
        items: [
          { kind: 'arc', param: 'cho_rate', x: 180, on: chorusFree },
          { kind: 'arc', param: 'dly_hp', x: 620, hue: 'filter', on: 'dly_on' },
          { kind: 'arc', param: 'dly_lp', x: 760, hue: 'filter', on: 'dly_on' },
          { kind: 'arc', param: 'rev_damp', x: 1100, hue: 'env', on: 'rev_on' },
          { kind: 'arc', param: 'rev_bass', x: 1260, hue: 'env', on: 'rev_on' },
        ],
      },
      {
        y: row2 + 45,
        hue: 'osc',
        items: [
          { kind: 'pen', param: 'dly_drive', x: 850, w: 110, hue: 'filter', on: 'dly_on' },
          { kind: 'pen', param: 'rev_pre', x: 1360, w: 120, hue: 'env', on: 'rev_on' },
        ],
      },
      {
        y: row2 + 109,
        hue: 'osc',
        items: [
          { kind: 'pen', param: 'dly_wow', x: 850, w: 110, hue: 'filter', on: 'dly_on' },
          { kind: 'pen', param: 'rev_width', x: 1360, w: 120, hue: 'env', on: 'rev_on' },
        ],
      },
      {
        y: row2 + 173,
        hue: 'osc',
        items: [
          { kind: 'pen', param: 'dly_diff', x: 850, w: 110, hue: 'filter', on: 'dly_on' },
          { kind: 'pen', param: 'rev_wow', x: 1360, w: 120, hue: 'env', on: 'rev_on' },
        ],
      },
    ],
  },
  {
    id: 'play',
    hero: Array.from({ length: 16 }, (_, i) => `arp_s${i + 1}`),
    rows: [
      { y: words, hue: 'you', x: 120, gap: 32, words: [{ toggle: 'arp_on' }, { toggle: 'arp_sync' }, { toggle: 'arp_hold' }, { gap: 60 }, { choice: 'arp_mode', on: 'arp_on' }] },
      {
        y: row1,
        hue: 'you',
        items: [
          { kind: 'tile', param: 'arp_rate', x: 120, swap: { when: 'arp_sync', to: 'arp_div' }, on: 'arp_on' },
          { kind: 'tile', param: 'arp_gate', x: 280, on: 'arp_on' },
          { kind: 'tile', param: 'arp_swing', x: 440, on: 'arp_on' },
          { kind: 'stepper', param: 'arp_oct', x: 675, on: 'arp_on' },
          { kind: 'stepper', param: 'arp_steps', x: 850, on: 'arp_on' },
          { kind: 'stepper', param: 'tempo', x: 1020 },
        ],
      },
      { y: row1 + 60, hue: 'osc', x: 1132, gap: 23, words: [{ choice: 'voice_mode' }] },
      { y: row1 + 145, hue: 'osc', x: 1132, words: [{ toggle: 'mpe_on' }] },
      { y: row1 + 143, hue: 'osc', items: [{ kind: 'pen', param: 'amp_vel', x: 1260, w: 220 }] },
      {
        y: row2,
        hue: 'osc',
        items: [
          { kind: 'stepper', param: 'voice_count', x: 195 },
          { kind: 'stepper', param: 'uni_count', x: 390 },
          { kind: 'arc', param: 'uni_detune', x: 580 },
          { kind: 'arc', param: 'uni_width', x: 740 },
          { kind: 'arc', param: 'amp_pan', x: 900 },
          { kind: 'stepper', param: 'bend_range', x: 1120 },
          { kind: 'stepper', param: 'mpe_range', x: 1370, on: 'mpe_on' },
        ],
      },
    ],
  },
];

/** The mod page's controls depend on which source is selected. */
export const lfoRows = (n: number): Row[] => [
  { y: words, hue: 'lfo', x: 120, words: [{ choice: `lfo${n}_mode` }, { gap: 24 }, { choice: `lfo${n}_trig` }, { gap: 24 }, { toggle: `lfo${n}_sync` }] },
  {
    y: words + 62,
    hue: 'lfo',
    items: [
      { kind: 'pen', param: `lfo${n}_rate`, x: 120, w: 420, swap: { when: `lfo${n}_sync`, to: `lfo${n}_div` } },
      { kind: 'pen', param: `lfo${n}_phase`, x: 590, w: 420 },
      { kind: 'pen', param: `lfo${n}_fade`, x: 1060, w: 420 },
    ],
  },
];
export const envRows = (n: number): Row[] => [
  {
    y: words + 62,
    hue: 'env',
    items: ['a', 'd', 's', 'r', 'ac', 'dc', 'rc'].map((part, i) => ({ kind: 'pen', param: `env${n}_${part}`, x: 120 + i * 200, w: 160 })),
  },
];
/** Curves for how velocity, key and pressure respond. */
export const curveParams: Record<string, string> = { velocity: 'vel_curve', key: 'key_curve', pressure: 'press_curve' };

/** The list of routes on the mod page: three columns of six. */
export const routeSlot = (i: number) => ({ x: 120 + Math.floor(i / 6) * 460, y: 626 + (i % 6) * 65, w: 440 });

export interface Slot {
  source: string;
  x: number;
  y: number;
  w: number;
  h: number;
}
/** The strip of sources: pictures for the ones with a shape, words for the rest. */
export const strip: { pictures: Slot[]; words: Slot[] } = {
  pictures: [
    ...[1, 2, 3, 4].map((n) => ({ source: `lfo${n}`, x: 120 + (n - 1) * 76, y: bands.strip.y, w: 60, h: 70 })),
    ...[1, 2, 3, 4].map((n) => ({ source: `env${n}`, x: 456 + (n - 1) * 88, y: bands.strip.y, w: 66, h: 70 })),
    ...[1, 2, 3, 4].map((n) => ({ source: `macro${n}`, x: 824 + (n - 1) * 108, y: bands.strip.y, w: 84, h: 70 })),
  ],
  words: ['velocity', 'key', 'wheel', 'bend', 'pressure', 'slide', 'expression', 'random'].map((source, i) => ({
    source,
    x: 1264 + Math.floor(i / 4) * 116,
    y: bands.strip.y + (i % 4) * 32,
    w: 104,
    h: 30,
  })),
};

/** Every parameter the layout gives a place to, for the test. */
export function placedParams(): Set<string> {
  const placed = new Set<string>(Object.values(curveParams));
  const rows = [...pages.flatMap((p) => p.rows), ...[1, 2, 3, 4].flatMap((n) => [...lfoRows(n), ...envRows(n)])];
  for (const page of pages) page.hero.forEach((id) => placed.add(id));
  for (const slot of strip.pictures) if (slot.source.startsWith('macro')) placed.add(slot.source);
  for (const row of rows) {
    if ('items' in row)
      for (const item of row.items) {
        placed.add(item.param);
        if (item.swap) placed.add(item.swap.to);
      }
    else
      for (const word of row.words) {
        if ('choice' in word) placed.add(word.choice);
        if ('toggle' in word) placed.add(word.toggle);
      }
  }
  return placed;
}
