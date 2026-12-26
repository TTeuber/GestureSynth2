// The whole window:
//
//   top band     name, pages, routing-view hint, scope, meters, palette
//   page         voice / mod / fx / play / routes
//   source strip every modulation source as a live picture you drag from
//   play strip   wheels, keyboard, macros (under their source chips)

import { metrics, sourceFamily, sourceHue } from "../theme/tokens";
import { Rect } from "./core/geom";
import { Node } from "./core/node";
import { root } from "./core/root";
import { SourceChip } from "./controls/source-chip";
import { Keyboard, kPages, MacroTile, TopBand, Wheel } from "./panels/chrome";
import { Page, Switcher } from "./panels/layout";
import { fxPage } from "./pages/fx";
import { modPage } from "./pages/mod";
import { playPage } from "./pages/play";
import { routesPage } from "./pages/routes";
import { voicePage } from "./pages/voice";
import { ui, type PageKey } from "./state";

const kStripY = 744;
const kChipH = 70;
const kPlayY = 836;
const kPlayH = 150;
const kGroupGap = 22;

export function showPage(page: PageKey): void {
  ui.page = page;
  root().invalidate();
}

function strip(): Page {
  const p = new Page();
  const sources = ui.store.sources;
  const groups = new Set(sources.map((s) => sourceFamily(s.key))).size;
  const avail = metrics.refW - 2 * metrics.gutter;
  const step = (avail + 10 - kGroupGap * (groups - 1)) / sources.length;
  const w = step - 10;

  let x = metrics.gutter;
  let family = sourceFamily(sources[0]?.key ?? "");
  let macroX = -1;
  for (const s of sources) {
    const f = sourceFamily(s.key);
    if (f !== family) {
      x += kGroupGap;
      family = f;
    }
    let onOpen: (() => void) | undefined;
    const n = Number(s.key.slice(-1)) - 1;
    if (f === "env")
      onOpen = () => {
        ui.editorEnv = n;
        showPage("mod");
      };
    else if (f === "lfo")
      onOpen = () => {
        ui.editorLfo = n;
        showPage("mod");
      };
    p.put(new SourceChip(s.key, s.label, onOpen), x, kStripY, w, kChipH);
    if (f === "macro") {
      if (macroX < 0) macroX = x;
      p.put(new MacroTile(n), x, kPlayY, w, kPlayH);
    }
    x += step;
  }

  p.put(new Wheel("bend", "bend"), metrics.gutter, kPlayY, 36, kPlayH);
  p.put(new Wheel("mod", "mod"), metrics.gutter + 52, kPlayY, 36, kPlayH);
  const kbX = metrics.gutter + 120;
  const kbR = (macroX > 0 ? macroX : metrics.refW - metrics.gutter) - 40;
  p.put(new Keyboard(), kbX, kPlayY, kbR - kbX, kPlayH - 10);
  return p;
}

export class App extends Node {
  private readonly top = new TopBand();
  private built = false;

  constructor() {
    super();
    this.add(this.top);
    this.top.onPage = showPage;
  }

  /** Builds the panel once the plugin has sent its parameter list */
  build(): void {
    if (this.built || !ui.store.ready) return;
    this.built = true;

    const pages = new Switcher(() => kPages.findIndex((p) => p.key === ui.page));
    const builders: Record<PageKey, () => Page> = { voice: voicePage, mod: modPage, fx: fxPage, play: playPage, routes: routesPage };
    for (const p of kPages) pages.add(builders[p.key]());
    this.add(pages);
    this.add(strip());

    root().modDragPainter = (g, d) => {
      const hue = sourceHue(d.source);
      const name = ui.store.sourceSpec(d.source)?.label ?? d.source;
      const key = d.target?.modDropKey(d.p) ?? null;
      const dst = key ? ui.store.spec(key) : null;
      const label = dst ? `${name} → ${dst.name.toLowerCase()}` : name;
      g.fill(new Rect(d.p.x - 7, d.p.y - 7, 14, 14), d.target ? hue.drag : hue.base);
      g.text(label, d.p.x + 14, d.p.y + 5, { size: "label", color: hue.lite });
    };
    this.layout();
    root().invalidate();
  }

  override layout(): void {
    this.top.setRect(new Rect(0, 0, metrics.refW, metrics.topBand));
    for (const c of this.children) if (c !== this.top) c.setRect(this.rect);
  }
}
