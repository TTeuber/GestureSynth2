import type { ControlOptions } from './control';
import { Arc, choicePicker, PenDot, Stepper, Tile, WordRow, wordToggle } from './controls';
import type { Hue } from './maths';
import type { Item, Row } from './layout';
import { info, isOn, norm } from './state';

// Turns the descriptions in layout.ts into controls.

function options(item: Item, hue: Hue): ControlOptions {
  const { param, label, swap, on } = item;
  return { param, label, swap, hue: item.hue ?? hue, enabled: on === undefined ? undefined : enabledBy(on) };
}

function enabledBy(on: string | [string, string[]]): ControlOptions['enabled'] {
  if (typeof on === 'string') return { by: [on], when: () => isOn(on) };
  const [param, words] = on;
  return { by: [param], when: () => words.includes(info(param).choices![Math.round(norm(param) * info(param).max)]) };
}

export function buildRows(parent: SVGGElement, rows: Row[]): void {
  for (const row of rows) {
    if ('items' in row) {
      for (const item of row.items) {
        const o = options(item, row.hue);
        if (item.kind === 'tile') new Tile(parent, o, item.x, row.y);
        else if (item.kind === 'arc') new Arc(parent, o, item.x, row.y + 90);
        else if (item.kind === 'stepper') new Stepper(parent, o, item.x, row.y);
        else new PenDot(parent, o, item.x, row.y, item.w);
      }
    } else {
      const words = new WordRow(parent, row.x, row.y, row.gap ?? 40, row.hue);
      for (const word of row.words) {
        if ('gap' in word) words.space(word.gap);
        else if ('toggle' in word) wordToggle(words, word.toggle, word.word);
        else choicePicker(words, word.choice, word.on ? () => isOn(word.on!) : undefined, word.on ? [word.on] : []);
      }
    }
  }
}
