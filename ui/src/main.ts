import "@fontsource-variable/geist";
import "./style.css";

import { createBackend } from "./bridge/backend";
import { Store } from "./model/store";
import { App } from "./ui/app";
import { Root } from "./ui/core/root";
import { ui, type PageKey } from "./ui/state";
import { metrics, setTheme } from "./theme/tokens";

async function main(): Promise<void> {
  // Canvas text needs the font loaded before the first draw
  await Promise.all(
    [metrics.weight.label, metrics.weight.title, metrics.weight.numeral].map((w) => document.fonts.load(`${w} 20px "Geist Variable"`)),
  ).catch(() => undefined);

  try {
    const saved = localStorage.getItem("gs2.palette");
    if (saved) setTheme(saved);
  } catch {
    // storage may be unavailable inside some hosts
  }

  const backend = await createBackend();

  // Errors inside a plugin's web view are otherwise invisible: forward them
  // (they land in the debugger output, and in GS2_UI_LOG when set)
  const report = (msg: string) => backend.send({ t: "log", msg });
  window.addEventListener("error", (e) => report(`error: ${e.message} at ${e.filename}:${e.lineno}`));
  window.addEventListener("unhandledrejection", (e) => report(`unhandled rejection: ${String(e.reason)}`));
  const store = new Store(backend);
  ui.store = store;

  // ?page=mod etc. opens a page directly (handy for screenshots and testing)
  const page = new URLSearchParams(location.search).get("page");
  if (page && ["voice", "mod", "fx", "play", "routes"].includes(page)) ui.page = page as PageKey;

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
    if (e.key === "Escape" && store.midiLearning) {
      store.midiLearnCancel();
      return true;
    }
    if (e.key === "Escape" && ui.selectedSource) {
      ui.selectedSource = null;
      ui.hoverSource = null;
      return true;
    }
    return false;
  });

  store.connect();
}

void main();
