import type { Hue } from './maths';

// Every colour in the synth comes from this file. A theme is a handful of OKLCH
// values: lightness 0..1, chroma, hue angle. To make a new one, copy an entry and
// change the angles. Rules that keep a theme working (from the forslike system):
//   - the five hues share one lightness and one chroma, and sit at least 45 degrees apart
//   - chroma between .07 and .11
//   - the accent is at least .15 lighter than the hues
// ui/test/themes.test.ts checks them.

export type Lch = [l: number, c: number, h: number];

export interface Theme {
  name: string;
  background: Lch; // the field everything sits on
  surface: Lch; // the top band
  overlay: Lch; // menus and the preset browser
  neutral: Lch; // text, handles, tracks
  accent: Lch; // whatever has your attention right now
  identity: [l: number, c: number];
  hues: Record<Hue, number>;
}

const forslike = { surface: [0.17, 0.012, 230] as Lch, overlay: [0.22, 0.014, 230] as Lch };

export const themes: Theme[] = [
  {
    // The Juno's red and blue stripes and orange buttons, the first GestureSynth's
    // green line on near-black, at forslike's muted strength.
    name: 'sixty',
    background: [0.148, 0.008, 172],
    surface: [0.178, 0.012, 172],
    overlay: [0.228, 0.014, 172],
    neutral: [0.8, 0.013, 120],
    accent: [0.87, 0.15, 95],
    identity: [0.64, 0.105],
    hues: { osc: 14, filter: 240, env: 155, lfo: 60, you: 305 },
  },
  {
    name: 'cascade',
    background: [0.152, 0.008, 248],
    ...forslike,
    neutral: [0.75, 0.015, 230],
    accent: [0.84, 0.15, 95],
    identity: [0.6, 0.08],
    hues: { osc: 20, filter: 240, env: 150, lfo: 320, you: 195 },
  },
  {
    name: 'zaba',
    background: [0.16, 0.012, 270],
    surface: [0.17, 0.014, 245],
    overlay: [0.22, 0.014, 245],
    neutral: [0.74, 0.02, 255],
    accent: [0.83, 0.15, 87],
    identity: [0.62, 0.085],
    hues: { osc: 350, filter: 195, env: 120, lfo: 305, you: 245 },
  },
  {
    name: 'cedar',
    background: [0.15, 0.008, 50],
    surface: [0.168, 0.012, 50],
    overlay: [0.22, 0.014, 50],
    neutral: [0.74, 0.02, 55],
    accent: [0.86, 0.085, 215],
    identity: [0.6, 0.095],
    hues: { osc: 40, filter: 238, env: 130, lfo: 85, you: 333 },
  },
  {
    name: 'darcula',
    background: [0.195, 0.006, 275],
    surface: [0.225, 0.008, 265],
    overlay: [0.265, 0.01, 265],
    neutral: [0.77, 0.027, 250],
    accent: [0.8, 0.15, 107],
    identity: [0.64, 0.09],
    hues: { osc: 55, filter: 245, env: 135, lfo: 310, you: 5 },
  },
];

/** OKLCH to sRGB hex. Out-of-range colours lose chroma, never hue. */
export function hex([l, c, h]: Lch): string {
  for (let chroma = c; ; chroma -= 0.002) {
    const a = chroma * Math.cos((h * Math.PI) / 180);
    const b = chroma * Math.sin((h * Math.PI) / 180);
    const L = (l + 0.3963377774 * a + 0.2158037573 * b) ** 3;
    const M = (l - 0.1055613458 * a - 0.0638541728 * b) ** 3;
    const S = (l - 0.0894841775 * a - 1.291485548 * b) ** 3;
    const rgb = [
      4.0767416621 * L - 3.3077115913 * M + 0.2309699292 * S,
      -1.2684380046 * L + 2.6097574011 * M - 0.3413193965 * S,
      -0.0041960863 * L - 0.7034186147 * M + 1.707614701 * S,
    ];
    if (chroma <= 0 || rgb.every((v) => v >= -0.0005 && v <= 1.0005)) {
      const byte = (v: number) => {
        const x = Math.min(1, Math.max(0, v));
        const s = x <= 0.0031308 ? 12.92 * x : 1.055 * x ** (1 / 2.4) - 0.055;
        return Math.round(s * 255).toString(16).padStart(2, '0');
      };
      return `#${rgb.map(byte).join('')}`;
    }
  }
}

/** Sets the CSS variables everything is drawn with. */
export function applyTheme(name: string): string {
  const theme = themes.find((t) => t.name === name) ?? themes[0];
  const style = document.documentElement.style;
  style.setProperty('--bg', hex(theme.background));
  style.setProperty('--surface', hex(theme.surface));
  style.setProperty('--overlay', hex(theme.overlay));
  style.setProperty('--n', hex(theme.neutral));
  style.setProperty('--accent', hex(theme.accent));
  style.setProperty('--grey', hex([0.5, 0, 0]));
  const [l, c] = theme.identity;
  for (const [hue, angle] of Object.entries(theme.hues)) {
    style.setProperty(`--${hue}`, hex([l, c, angle]));
    style.setProperty(`--${hue}-hover`, hex([l + 0.07, c, angle]));
    style.setProperty(`--${hue}-drag`, hex([l + 0.14, c, angle]));
  }
  return theme.name;
}
