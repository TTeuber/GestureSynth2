import { describe, expect, it } from 'vitest';
import { hex, themes } from '../src/themes';

const luminance = (h: string) => {
  const [r, g, b] = [1, 3, 5].map((i) => {
    const v = parseInt(h.slice(i, i + 2), 16) / 255;
    return v <= 0.04045 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4;
  });
  return 0.2126 * r + 0.7152 * g + 0.0722 * b;
};
const contrast = (a: string, b: string) => {
  const [x, y] = [luminance(a), luminance(b)].sort((p, q) => q - p);
  return (x + 0.05) / (y + 0.05);
};

describe.each(themes)('theme $name', (t) => {
  const angles = Object.values(t.hues);
  it('keeps its hues apart', () => {
    for (let i = 0; i < angles.length; i++)
      for (let j = 0; j < i; j++) {
        const d = Math.abs(angles[i] - angles[j]) % 360;
        expect(Math.min(d, 360 - d)).toBeGreaterThanOrEqual(45);
      }
  });
  it('stays muted, with an accent that stands out', () => {
    expect(t.identity[1]).toBeGreaterThanOrEqual(0.07);
    expect(t.identity[1]).toBeLessThanOrEqual(0.11);
    expect(t.accent[0] - t.identity[0]).toBeGreaterThanOrEqual(0.15);
  });
  it('is readable: text on the background, and background-coloured text on every fill', () => {
    const back = hex(t.background);
    expect(contrast(hex(t.neutral), back)).toBeGreaterThan(7);
    expect(contrast(hex(t.neutral), hex(t.overlay))).toBeGreaterThan(5);
    for (const angle of angles) expect(contrast(hex([...t.identity, angle]), back)).toBeGreaterThan(4.5);
  });
});

it('converts oklch correctly', () => {
  expect(hex([1, 0, 0])).toBe('#ffffff');
  expect(hex([0, 0, 0])).toBe('#000000');
  expect(hex([0.62796, 0.25768, 29.234])).toBe('#ff0000');
});
