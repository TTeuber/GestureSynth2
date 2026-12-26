// Pictures of every page:  npm run shots -- <folder> [theme]
import { mkdirSync } from 'node:fs';
import { join } from 'node:path';
import { openPage } from './browser.mjs';

const folder = process.argv[2] ?? '../screenshots';
const theme = process.argv[3] ?? '';
mkdirSync(folder, { recursive: true });
const page = await openPage({ query: `demo&theme=${theme}` });
const name = (s) => join(folder, `${theme ? `${theme}-` : ''}${s}.png`);
try {
  const tab = (label) => page.run(`document.querySelector('.tab[aria-label="${label}"] .hit').dispatchEvent(new PointerEvent('pointerdown', { button: 0 }))`);
  await page.shot(name('synth-idle'));
  await page.drag([[700, 1270], [702, 1268]], { hold: true });
  await page.wait(700);
  for (const label of ['synth', 'mod', 'fx', 'play']) {
    await tab(label);
    await page.wait(250);
    await page.shot(name(label));
  }
} finally {
  if (page.problems.length) console.log(page.problems.join('\n'));
  await page.close();
}
