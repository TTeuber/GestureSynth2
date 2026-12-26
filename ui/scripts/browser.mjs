// A few lines of Chrome DevTools Protocol: enough to open the page, play it with a
// mouse and keyboard, and take pictures. Uses the Chrome already on the machine.
import { spawn } from 'node:child_process';
import { existsSync, mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { createServer } from 'vite';
import { tmpdir } from 'node:os';
import { join } from 'node:path';

const places = [
  process.env.CHROME,
  '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome',
  '/usr/bin/google-chrome',
  '/usr/bin/chromium',
  'C:/Program Files/Google/Chrome/Application/chrome.exe',
];

export async function openPage({ query = '', width = 1600, height = 1340, scale = 1 } = {}) {
  const chrome = places.find((p) => p && existsSync(p));
  if (!chrome) throw new Error('Chrome not found. Set CHROME to its path.');
  const server = await createServer({ server: { port: 5199, strictPort: false }, logLevel: 'error' });
  await server.listen();
  const url = `${server.resolvedUrls.local[0]}?${query}`;

  const profile = mkdtempSync(join(tmpdir(), 'gs2-chrome-'));
  const child = spawn(chrome, ['--headless=new', '--remote-debugging-port=0', `--user-data-dir=${profile}`, '--no-first-run', '--no-default-browser-check', '--disable-background-networking', '--hide-scrollbars', `--window-size=${width},${height}`, 'about:blank']);
  const endpoint = await new Promise((resolve, reject) => {
    let log = '';
    child.stderr.on('data', (d) => {
      log += d;
      const m = /ws:\/\/[^\s]+/.exec(log);
      if (m) resolve(m[0]);
    });
    child.on('exit', () => reject(new Error(`Chrome stopped: ${log}`)));
  });
  const origin = endpoint.replace('ws:', 'http:').replace(/\/devtools.*/, '');
  const target = (await (await fetch(`${origin}/json/list`)).json()).find((t) => t.type === 'page');
  const socket = new WebSocket(target.webSocketDebuggerUrl);
  await new Promise((r) => (socket.onopen = r));

  let id = 0;
  const waiting = new Map();
  const problems = [];
  socket.onmessage = ({ data }) => {
    const m = JSON.parse(data);
    if (m.id) {
      const { resolve, reject } = waiting.get(m.id);
      waiting.delete(m.id);
      if (m.error) reject(new Error(m.error.message));
      else resolve(m.result);
    } else if (m.method === 'Runtime.exceptionThrown') problems.push(m.params.exceptionDetails.exception?.description ?? m.params.exceptionDetails.text);
    else if (m.method === 'Runtime.consoleAPICalled' && m.params.type === 'error') problems.push(m.params.args.map((a) => a.value ?? a.description).join(' '));
  };
  const cdp = (method, params = {}) =>
    new Promise((resolve, reject) => {
      waiting.set(++id, { resolve, reject });
      socket.send(JSON.stringify({ id, method, params }));
    });

  await cdp('Runtime.enable');
  await cdp('Page.enable');
  await cdp('Emulation.setDeviceMetricsOverride', { width, height, deviceScaleFactor: scale, mobile: false });
  await cdp('Page.navigate', { url });

  const wait = (ms) => new Promise((r) => setTimeout(r, ms));
  const page = {
    problems,
    wait,
    async run(expression) {
      const r = await cdp('Runtime.evaluate', { expression, awaitPromise: true, returnByValue: true });
      if (r.exceptionDetails) throw new Error(r.exceptionDetails.exception?.description ?? r.exceptionDetails.text);
      return r.result.value;
    },
    /** Reads the page's own state, by way of the module the dev server has already loaded. */
    state: (expression) => page.run(`import('/src/state.ts').then(({ state, norm, value }) => (${expression}))`),
    // Coordinates are in the page's own 1600-wide units.
    async mouse(type, x, y, o = {}) {
      const k = width / 1600;
      await cdp('Input.dispatchMouseEvent', { type, x: x * k, y: y * k, button: o.button ?? (type === 'mouseMoved' && !o.held ? 'none' : 'left'), buttons: o.held || type === 'mousePressed' ? 1 : 0, clickCount: o.count ?? 1, modifiers: o.modifiers ?? 0, deltaX: 0, deltaY: o.deltaY ?? 0 });
    },
    async click(x, y, o) {
      await page.mouse('mouseMoved', x, y);
      await page.mouse('mousePressed', x, y, o);
      await page.mouse('mouseReleased', x, y, o);
      await wait(60);
    },
    async doubleClick(x, y) {
      await page.click(x, y);
      await page.click(x, y, { count: 2 });
    },
    /** Presses, moves through each point in small steps, and releases unless told to hold. */
    async drag(points, { hold = false, pause = 0, modifiers = 0 } = {}) {
      const [first, ...rest] = points;
      await page.mouse('mouseMoved', ...first);
      await page.mouse('mousePressed', ...first, { modifiers });
      let [x, y] = first;
      for (const [nx, ny] of rest) {
        for (let i = 1; i <= 8; i++) await page.mouse('mouseMoved', x + ((nx - x) * i) / 8, y + ((ny - y) * i) / 8, { held: true, modifiers });
        [x, y] = [nx, ny];
        await wait(pause);
      }
      if (!hold) await page.mouse('mouseReleased', x, y, { modifiers });
      await wait(60);
    },
    async type(keys) {
      for (const key of keys) {
        await cdp('Input.dispatchKeyEvent', { type: 'keyDown', key, text: key.length === 1 ? key : undefined, windowsVirtualKeyCode: { Enter: 13, Escape: 27, Backspace: 8 }[key] });
        await cdp('Input.dispatchKeyEvent', { type: 'keyUp', key });
      }
      await wait(60);
    },
    /** Makes pictures transparent where the page is. */
    clear: () => cdp('Emulation.setDefaultBackgroundColorOverride', { color: { r: 0, g: 0, b: 0, a: 0 } }),
    async shot(path) {
      const { data } = await cdp('Page.captureScreenshot', { format: 'png' });
      writeFileSync(path, Buffer.from(data, 'base64'));
    },
    async close() {
      socket.close();
      child.removeAllListeners('exit');
      const gone = new Promise((r) => child.on('exit', r));
      child.kill();
      await gone;
      rmSync(profile, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 });
      await server.close();
    },
  };
  for (let i = 0; i < 100; i++) {
    if (await page.run("!!document.querySelector('[data-page]') && document.fonts.status === 'loaded'").catch(() => false)) break;
    await wait(100);
  }
  await wait(300);
  return page;
}
