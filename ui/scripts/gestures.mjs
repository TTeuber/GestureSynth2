// Plays the page in a real browser with a mouse and keyboard, against the stand-in
// synth, and checks what happened:  npm run gestures [folder for pictures]
import assert from 'node:assert/strict';
import { mkdirSync } from 'node:fs';
import { join } from 'node:path';
import { openPage } from './browser.mjs';

const folder = process.argv[2];
if (folder) mkdirSync(folder, { recursive: true });
const page = await openPage({ query: 'demo' });
const near = (a, b, by = 0.02) => assert.ok(Math.abs(a - b) <= by, `${a} is not within ${by} of ${b}`);
const norm = (id) => page.state(`norm('${id}')`);
const routes = () => page.state('state.routes');
const depth = async (from, to) => (await routes()).find((r) => r.from === from && r.to === to)?.depth;
const shot = (name) => (folder ? page.shot(join(folder, `${name}.png`)) : undefined);
/** The middle of a source in the strip, wherever the layout has put it. */
const source = (id) =>
  page.run(`(() => {
    const n = (k) => Number(document.querySelector('[aria-label="source ${id}"]').getAttribute(k));
    return [n('x') + n('width') / 2, n('y') + n('height') / 2];
  })()`);
const tab = async (x) => page.click(x, 60);
const tabs = { synth: 550, mod: 684, fx: 785, play: 884 };

let failed = 0;
async function check(name, run) {
  try {
    await run();
    console.log(`ok    ${name}`);
  } catch (e) {
    failed++;
    console.log(`FAIL  ${name}\n      ${e.message}`);
    await shot(`failed-${failed}`);
  }
}

await check('dragging a tile sets its value, one tile height for the whole range', async () => {
  const before = await norm('osc_noise');
  await page.drag([[660, 700], [660, 590]]);
  near((await norm('osc_noise')) - before, 0.5);
});
await check('shift makes the drag four times finer', async () => {
  const before = await norm('osc_noise');
  await page.drag([[660, 600], [660, 710]], { modifiers: 8 });
  near((await norm('osc_noise')) - before, -0.125);
});
await check('the wheel nudges', async () => {
  const before = await norm('osc_noise');
  await page.mouse('mouseWheel', 660, 650, { deltaY: -150 });
  await page.wait(60);
  near((await norm('osc_noise')) - before, 0.1);
});
await check('double-click resets', async () => {
  await page.doubleClick(660, 650);
  assert.equal(await norm('osc_noise'), 0);
});
await check('a value can be typed, with units', async () => {
  await page.click(880, 650);
  await page.type(['2', '.', '5', 'k', 'Enter']);
  near(await page.state(`value('lp_cut')`), 2500, 5);
  await page.type(['9', 'Escape']);
  near(await page.state(`value('lp_cut')`), 2500, 5);
});
await check('undo and redo step over whole edits', async () => {
  const now = await norm('lp_cut');
  await page.drag([[880, 650], [880, 750]]);
  assert.notEqual(await norm('lp_cut'), now);
  await page.run(`import('/src/state.ts').then(({ send }) => send({ t: 'undo' }))`);
  await page.wait(60);
  near(await norm('lp_cut'), now, 0.001);
  await page.run(`import('/src/state.ts').then(({ send }) => send({ t: 'redo' }))`);
  await page.wait(60);
  assert.notEqual(await norm('lp_cut'), now);
});

const lfo2 = await source('lfo2');
await check('dropping a source on a control routes it at a quarter', async () => {
  await page.drag([lfo2, [500, 900], [660, 650]]);
  near(await depth('lfo2', 'osc_noise'), 0.25);
  assert.equal(await page.state('state.armed'), 'lfo2');
  assert.equal((await routes()).filter((r) => r.from === 'lfo2').length, 1, 'controls it passed over must be left alone');
  await shot('armed');
});
await check('while a source is armed, dragging a control sets the depth and not the value', async () => {
  const before = await norm('osc_saw');
  await page.drag([[180, 700], [180, 570]]);
  assert.equal(await norm('osc_saw'), before);
  near(await depth('lfo2', 'osc_saw'), 0.5);
});
await check('escape lets go of the source', async () => {
  await page.type(['Escape']);
  assert.equal(await page.state('state.armed'), null);
});
await check('holding still over a control catches it, and moving then sets the depth', async () => {
  await page.drag([await source('env2'), [600, 900], [1040, 700]], { hold: true });
  await page.wait(350);
  await page.mouse('mouseMoved', 1040, 640, { held: true });
  await page.mouse('mouseMoved', 1040, 596, { held: true });
  await shot('catching');
  await page.mouse('mouseReleased', 1040, 596);
  await page.wait(60);
  near(await depth('env2', 'lp_res'), 0.25 + 104 / 260);
  await page.type(['Escape']);
});
await check('dropping a source on nothing changes nothing', async () => {
  const before = JSON.stringify(await routes());
  await page.drag([lfo2, [660, 650], [770, 540]]);
  assert.equal(JSON.stringify(await routes()), before);
  assert.equal(await page.state('state.armed'), null);
});
await check('a source can be dropped on the pictures too', async () => {
  await page.drag([lfo2, [400, 300]]);
  near(await depth('lfo2', 'osc_pw'), 0.25);
  await page.type(['Escape']);
});
await check('the filter picture moves cutoff and resonance together', async () => {
  const before = [await norm('lp_cut'), await norm('lp_res')];
  await page.drag([[1000, 300], [1038, 244]]);
  near((await norm('lp_cut')) - before[0], 0.1);
  near((await norm('lp_res')) - before[1], 0.2);
});
await check('right-click lists what moves a control', async () => {
  await page.click(1040, 650, { button: 'right' });
  await shot('control-menu');
  assert.match(await page.run('document.querySelector(".sheet").parentNode.textContent'), /filter resonance.*env 2/);
  await page.type(['Escape']);
  assert.equal(await page.run('document.querySelector(".sheet")'), null);
});

await check('the keys play, bend and press', async () => {
  await page.drag([[700, 1280], [760, 1200]], { hold: true });
  await page.wait(80);
  assert.equal(await page.state('state.meters.voices'), 1);
  assert.ok((await page.state('state.meters.sources[15]')) > 0.05, 'bend');
  assert.ok((await page.state('state.meters.sources[16]')) > 0.3, 'pressure');
  await page.mouse('mouseReleased', 760, 1200);
  await page.wait(60);
  assert.deepEqual(await page.state('state.meters.notes'), [0, 0, 0, 0]);
});
await check('the computer keyboard plays too', async () => {
  const counted = await page.run(`(async () => {
    const press = (type) => window.dispatchEvent(new KeyboardEvent(type, { key: 'a' }));
    press('keydown');
    await new Promise((r) => setTimeout(r, 80));
    const { state } = await import('/src/state.ts');
    const n = state.meters.voices;
    press('keyup');
    return n;
  })()`);
  assert.equal(counted, 1);
});

await check('the lfo can be redrawn', async () => {
  await tab(tabs.mod);
  await page.click(...(await source('lfo1')));
  assert.equal(await page.state('state.selected'), 'lfo1');
  await page.type(['Escape']);
  await page.drag([[460, 170], [460, 300]]);
  near((await page.state('state.shapes[0][1][1]')), 0.5, 0.05);
  await page.doubleClick(630, 200);
  assert.equal(await page.state('state.shapes[0].length'), 6);
  await page.doubleClick(630, 200);
  assert.equal(await page.state('state.shapes[0].length'), 5);
  await page.click(1230, 490); // ramp down
  await shot('lfo-shapes');
  assert.ok((await page.state('state.shapes[0].length')) < 5);
});
await check('a route tile edits its depth, direction and existence', async () => {
  const first = async () => (await routes())[0];
  await page.drag([[300, 654], [344, 654]]);
  near((await first()).depth, 0.75, 0.02);
  const was = (await first()).bipolar;
  await page.click(534, 654);
  assert.equal((await first()).bipolar, !was);
  const count = (await routes()).length;
  await page.doubleClick(300, 654);
  assert.equal((await routes()).length, count - 1);
  await page.type(['Escape']);
});
await check('envelopes, curves, macros and players each have an editor', async () => {
  await page.click(...(await source('env2')));
  await shot('mod-env');
  await page.click(...(await source('macro1')));
  await shot('mod-macro');
  await page.click(...(await source('velocity')));
  await shot('mod-velocity');
  await page.click(...(await source('bend')));
  await shot('mod-bend');
  await page.type(['Escape']);
});
await check('a macro can be renamed', async () => {
  await page.click(...(await source('macro2')), { button: 'right' });
  await page.wait(80);
  await page.run(`document.querySelector('.field').value = 'Glow'`);
  await page.type(['Enter']);
  assert.equal(await page.state('state.macros[1]'), 'glow');
});

await check('painting across the arp sets steps', async () => {
  await tab(tabs.play);
  await page.drag([[160, 300], [500, 300]]);
  for (let i = 1; i <= 5; i++) near(await norm(`arp_s${i}`), 0.5);
  await page.click(690, 650 - 0); // the right-hand octave triangle is at 737
  const before = await page.state(`value('arp_oct')`);
  await page.click(737, 650);
  assert.equal(await page.state(`value('arp_oct')`), before + 1);
});
await check('presets open, filter, load and save', async () => {
  await page.click(1161, 60);
  await shot('presets');
  await page.run(`document.querySelector('.item[aria-label="glass air"] .hit').dispatchEvent(new MouseEvent('click'))`);
  await page.wait(80);
  assert.equal(await page.state('state.preset.name'), 'glass air');
  await page.click(1397, 60);
  await page.wait(80);
  await shot('save');
  await page.run(`document.querySelector('.field').value = 'mine'`);
  await page.type(['Enter']);
  await page.wait(80);
  assert.equal(await page.state('state.preset.id'), 'user/mine');
});
await check('the menu changes the look and hides the keys', async () => {
  await page.click(1462, 60);
  await shot('menu');
  await page.run(`document.querySelector('.item[aria-label="zaba"] .hit').dispatchEvent(new MouseEvent('click'))`);
  await page.wait(50);
  await shot('zaba');
  await page.run(`document.querySelector('.item[aria-label="hide keys"] .hit').dispatchEvent(new MouseEvent('click'))`);
  await page.wait(50);
  assert.equal(await page.run('document.querySelector("svg").getAttribute("viewBox")'), '0 0 1600 1200');
});
await check('nothing went wrong in the console', async () => assert.deepEqual(page.problems, []));

await page.close();
console.log(failed ? `${failed} failed` : 'all passed');
process.exit(failed ? 1 : 0);
