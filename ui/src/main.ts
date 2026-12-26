import "@fontsource-variable/geist";
import "./style.css";

import { createBackend } from "./bridge/backend";
import { Store } from "./model/store";
import { App } from "./ui/app";
import { Root } from "./ui/core/root";
import { ui } from "./ui/state";
import { metrics } from "./theme/tokens";

async function main(): Promise<void> {
  // Canvas text needs the font loaded before the first draw
  await Promise.all(
    [metrics.weight.label, metrics.weight.title, metrics.weight.numeral].map((w) => document.fonts.load(`${w} 20px "Geist Variable"`)),
  ).catch(() => undefined);

  const backend = await createBackend();
  const store = new Store(backend);
  ui.store = store;

  const app = new App();
  const canvas = document.getElementById("app") as HTMLCanvasElement;
  const r = new Root(canvas, app);

  store.onChange(() => {
    app.build();
    r.invalidate();
  });
  store.onFrame(() => r.invalidate());

  r.onKey((e) => {
    const mod = e.metaKey || e.ctrlKey;
    if (mod && e.key.toLowerCase() === "z") {
      if (e.shiftKey) store.redo();
      else store.undo();
      return true;
    }
    if (e.key === "Escape" && ui.selectedSource) {
      ui.selectedSource = null;
      return true;
    }
    return false;
  });

  store.connect();
}

void main();
