// Renders assets/icon.svg to assets/icon.png:  node scripts/icon.mjs
import { readFileSync } from 'node:fs';
import { openPage } from './browser.mjs';

const page = await openPage({ width: 1024, height: 1024 });
await page.run(`document.open(); document.write(${JSON.stringify(`<body style="margin:0;background:transparent">${readFileSync('../assets/icon.svg', 'utf8')}`)}); document.close()`);
await page.clear();
await page.shot('../assets/icon.png');
await page.close();
