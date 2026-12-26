import { describe, expect, it } from 'vitest';
import params from '../src/dev/params.json';
import { bands, type Item, kMargin, kRight, pages, placedParams, routeSlot, strip } from '../src/layout';
import { kMaxRoutes } from '../src/state';

const ids = new Set(params.map((p) => p.id));
const modulatable = new Set(params.filter((p) => 'mod' in p).map((p) => p.id));

const width = { tile: 120, arc: 120, stepper: 150, pen: 0 };
function span(item: Item): [number, number] {
  if (item.kind === 'pen') return [item.x, item.x + item.w];
  if (item.kind === 'tile') return [item.x, item.x + 120];
  return [item.x - width[item.kind] / 2, item.x + width[item.kind] / 2];
}

describe('layout', () => {
  it('gives every parameter a control, and has no control without a parameter', () => {
    const placed = placedParams();
    expect([...ids].filter((id) => !placed.has(id))).toEqual([]);
    expect([...placed].filter((id) => !ids.has(id))).toEqual([]);
  });
  it('keeps to the margins, with nothing overlapping its neighbour', () => {
    for (const page of pages)
      for (const row of page.rows) {
        if (!('items' in row)) continue;
        const spans = row.items.map(span).sort((a, b) => a[0] - b[0]);
        expect(spans[0][0]).toBeGreaterThanOrEqual(kMargin);
        expect(spans[spans.length - 1][1]).toBeLessThanOrEqual(kRight);
        for (let i = 1; i < spans.length; i++) expect(spans[i][0], page.id).toBeGreaterThanOrEqual(spans[i - 1][1] + 15);
      }
  });
  it('uses tiles and arcs for whatever can be modulated, and pen dots only for what cannot', () => {
    for (const page of pages)
      for (const row of page.rows)
        if ('items' in row)
          for (const item of row.items) if (item.kind === 'pen' || item.kind === 'stepper') expect(modulatable.has(item.param), item.param).toBe(false);
  });
  it('has room for every route above the strip', () => {
    const last = routeSlot(kMaxRoutes - 1);
    expect(last.x + last.w).toBeLessThanOrEqual(kRight);
    expect(routeSlot(5).y + 56).toBeLessThan(bands.strip.y);
    for (const s of [...strip.pictures, ...strip.words]) expect(s.x + s.w).toBeLessThanOrEqual(kRight + 4);
  });
});
