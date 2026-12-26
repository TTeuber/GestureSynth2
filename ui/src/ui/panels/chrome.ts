// Parts of the window that stay put across pages: the top band, the source
// strip, the macros, the wheels and the keyboard.

import { metrics, palettes, setTheme, sourceHue, theme } from "../../theme/tokens";
import { Gfx } from "../core/gfx";
import { Rect } from "../core/geom";
import { Node, type PointerInfo } from "../core/node";
import { root } from "../core/root";
import { Tile } from "../controls/tile";
import { ui, type PageKey } from "../state";
import { PresetBrowser } from "./preset-browser";

export const kPages: { key: PageKey; label: string }[] = [
  { key: "voice", label: "voice" },
  { key: "mod", label: "mod" },
  { key: "fx", label: "fx" },
  { key: "play", label: "play" },
  { key: "routes", label: "routes" },
];

// --- Top band ----------------------------------------------------------------------------

export class TopBand extends Node {
  onPage: (page: PageKey) => void = () => {};

  constructor() {
    super();
    this.interactive = true;
    this.cursor = "pointer";
  }

  private tabRects(g: Gfx): Rect[] {
    let x = 300;
    return kPages.map((p) => {
      const w = g.measure(p.label, "label");
      const r = new Rect(x - 10, 0, w + 20, metrics.topBand);
      x += w + 38;
      return r;
    });
  }

  /** Previous / next arrows and the preset name (which opens the browser) */
  private presetRects(g: Gfx): { prev: Rect; next: Rect; name: Rect } {
    const x = 820;
    const w = Math.max(120, g.measure(ui.store.currentPreset.name.toLowerCase(), "label") + 24);
    return { prev: new Rect(x - 6, 14, 26, 32), next: new Rect(x + 22, 14, 26, 32), name: new Rect(x + 56, 14, w, 32) };
  }

  private paletteRect(): Rect {
    return new Rect(metrics.refW - metrics.gutter - 40, 14, 40, 32);
  }

  override draw(g: Gfx): void {
    const t = theme();
    const r = this.rect;
    g.fill(r, t.surface);
    g.text("gesture synth 2", metrics.gutter, 38, { size: "title" });

    this.tabRects(g).forEach((tr, i) => {
      const p = kPages[i];
      const on = ui.page === p.key;
      g.text(p.label, tr.cx, 37, { size: "label", align: "center", alpha: on ? 1 : metrics.opacity.inactiveText });
      if (on) {
        const w = g.measure(p.label, "label");
        g.fill(new Rect(tr.cx - w / 2, 45, w, metrics.stroke), t.accent);
      }
    });

    // MIDI learn or routing view hint, or the patch name
    const sel = ui.selectedSource;
    const learning = ui.store.ready ? ui.store.midiLearning : null;
    if (learning) {
      g.text(`move a midi control for ${ui.store.spec(learning).name.toLowerCase()} · esc cancels`, 820, 37, { size: "label", color: t.accent });
    } else if (sel) {
      const hue = sourceHue(sel);
      const name = ui.store.sourceSpec(sel)?.label ?? sel;
      g.text(`${name} · drag a control to set depth · esc ends`, 820, 37, { size: "label", color: hue.lite });
    } else if (!ui.store.ready) {
      g.text("connecting…", 820, 37, { size: "label", alpha: metrics.opacity.readout });
    } else {
      const pr = this.presetRects(g);
      const ink = t.ink;
      g.triangle(pr.prev.x + 7, 23, 10, 14, "left", ink, metrics.opacity.readout);
      g.triangle(pr.next.x + 7, 23, 10, 14, "right", ink, metrics.opacity.readout);
      const name = ui.store.currentPreset.name.toLowerCase();
      const open = PresetBrowser.isOpen();
      g.text(name, pr.name.x, 37, { size: "label" });
      const nw = g.measure(name, "label");
      if (open) g.fill(new Rect(pr.name.x, 44, nw, metrics.stroke), t.panel.base);
      // Edited since loaded: a small mark after the name
      if (ui.store.presetModified) g.dot(pr.name.x + nw + 10, 31, 3, ink, metrics.opacity.readout);
    }

    this.drawScope(g, new Rect(1250, 12, 190, 36));
    this.drawMeters(g, new Rect(1456, 12, 18, 36));

    // Palette: three squares in the source hues; click to change palette
    const pr = this.paletteRect();
    const fams = ["env", "lfo", "macro"] as const;
    fams.forEach((f, i) => g.fill(new Rect(pr.x + 4 + i * 12, pr.cy - 5, 10, 10), t.sources[f].base, this.hovered ? 1 : 0.7));
  }

  private drawScope(g: Gfx, b: Rect): void {
    const f = ui.store.frame;
    if (!f) return;
    const scope = f.scope();
    // Show about three cycles of the newest note so the shape reads
    const hz = f.scopeHz > 1 ? f.scopeHz : 220;
    const span = Math.min(scope.length, Math.max(32, Math.round((48000 / hz) * 3)));
    const n = 160;
    const xs = new Float32Array(n);
    const ys = new Float32Array(n);
    for (let i = 0; i < n; i++) {
      const idx = scope.length - span + Math.floor((i / (n - 1)) * (span - 1));
      xs[i] = b.x + (i / (n - 1)) * b.w;
      ys[i] = b.cy - Math.max(-1, Math.min(1, scope[idx] * 1.6)) * (b.h / 2);
    }
    const t = theme();
    g.glow(t.panel.base, () => g.strokePath(Gfx.path(xs, ys), t.panel.base, 0.9));
  }

  private drawMeters(g: Gfx, b: Rect): void {
    const f = ui.store.frame;
    const t = theme();
    const w = 7;
    [f?.peakL ?? 0, f?.peakR ?? 0].forEach((peak, i) => {
      const bar = new Rect(b.x + i * (w + 4), b.y, w, b.h);
      g.fill(bar, t.ink, metrics.opacity.track);
      const db = 20 * Math.log10(Math.max(1e-5, peak));
      const lvl = Math.max(0, Math.min(1, (db + 48) / 48));
      g.fill(bar.bottom(lvl * bar.h), t.panel.base);
      if (peak >= 0.99) g.fill(new Rect(bar.x, bar.y - 5, w, 3), t.accent);
    });
  }

  override onPointerDown(e: PointerInfo): boolean {
    const g = root().g;
    const tabs = this.tabRects(g);
    const i = tabs.findIndex((r) => r.contains(e));
    if (i >= 0) {
      PresetBrowser.close();
      this.onPage(kPages[i].key);
      return false;
    }
    if (ui.store.ready && !ui.selectedSource) {
      const pr = this.presetRects(g);
      if (pr.prev.contains(e)) ui.store.stepPreset(-1);
      else if (pr.next.contains(e)) ui.store.stepPreset(1);
      else if (pr.name.contains(e)) PresetBrowser.toggle();
      root().invalidate();
    }
    if (this.paletteRect().expand(6).contains(e)) {
      const idx = palettes.findIndex((p) => p.key === theme().key);
      setTheme(palettes[(idx + 1) % palettes.length].key);
      try {
        localStorage.setItem("gs2.palette", theme().key);
      } catch {
        // storage may be unavailable inside some hosts
      }
      root().invalidate();
    }
    return false;
  }
}

// --- Macros --------------------------------------------------------------------------------

/** A macro's value, in the macro hue (macros are sources as well as controls) */
export class MacroTile extends Tile {
  constructor(readonly index: number) {
    super(`macro${index + 1}`, `m${index + 1}`);
  }

  override fillColor(): string {
    const h = sourceHue(`macro${this.index + 1}`);
    return this.isDragging() ? h.drag : this.hovered ? h.hover : h.base;
  }
}

// --- Wheels -------------------------------------------------------------------------------------

export class Wheel extends Node {
  private value: number;
  private dragging = false;

  constructor(
    readonly kind: "bend" | "mod",
    readonly name: string,
  ) {
    super();
    this.interactive = true;
    this.cursor = "ns-resize";
    this.value = 0;
  }

  /** Shows what the engine sees (a MIDI controller may be moving it) unless being dragged here */
  private shown(): number {
    if (this.dragging) return this.value;
    const v = ui.store.sourceValue(this.kind === "bend" ? "pitchbend" : "modwheel");
    return Math.max(this.kind === "bend" ? -1 : 0, Math.min(1, v));
  }

  private send(): void {
    if (this.kind === "bend") {
      const v = Math.round(8192 + this.value * 8191);
      ui.store.sendMidi([0xe0, v & 0x7f, (v >> 7) & 0x7f]);
    } else ui.store.sendMidi([0xb0, 1, Math.round(this.value * 127)]);
  }

  override draw(g: Gfx): void {
    const r = this.rect.withTrimmedBottom(26);
    const t = theme();
    const color = this.dragging ? t.panel.drag : this.hovered ? t.panel.hover : t.panel.base;
    const value = this.shown();
    if (this.kind === "bend") {
      const y = r.cy - value * (r.h / 2);
      const fill = y < r.cy ? new Rect(r.x, y, r.w, r.cy - y) : new Rect(r.x, r.cy, r.w, y - r.cy);
      g.fill(new Rect(r.x, r.y, r.w, r.h), t.ink, metrics.opacity.track * 0.6);
      g.fill(fill.h < metrics.stroke ? new Rect(r.x, r.cy - 1.5, r.w, 3) : fill, color);
    } else {
      g.fill(new Rect(r.x, r.y, r.w, r.h), t.ink, metrics.opacity.track * 0.6);
      g.fill(r.bottom(Math.max(metrics.stroke, value * r.h)), color);
    }
    g.text(this.name, this.rect.cx, this.rect.b - 6, { size: "small", align: "center", alpha: metrics.opacity.readout });
  }

  override onPointerDown(e: PointerInfo): boolean {
    if (e.button !== 0) return false;
    this.dragging = true;
    this.onPointerMove(e);
    return true;
  }

  override onPointerMove(e: PointerInfo): void {
    const r = this.rect.withTrimmedBottom(26);
    const t = Math.max(0, Math.min(1, (r.b - e.y) / r.h));
    this.value = this.kind === "bend" ? t * 2 - 1 : t;
    this.send();
  }

  override onPointerUp(): void {
    this.dragging = false;
    if (this.kind === "bend") {
      // Spring back to centre
      this.value = 0;
      this.send();
    }
  }
}

// --- Keyboard ------------------------------------------------------------------------------------

const kBlack = new Set([1, 3, 6, 8, 10]);
const kQwerty = "awsedftgyhujkolp;'";

export class Keyboard extends Node {
  low = 36; // C2
  octaves = 4;
  private mouseNote = -1;
  private qwertyOctave = 4; // C4 = 60
  private qwertyDown = new Map<string, number>();

  constructor() {
    super();
    this.interactive = true;
    this.cursor = "pointer";
    window.addEventListener("keydown", (e) => this.key(e, true));
    window.addEventListener("keyup", (e) => this.key(e, false));
    window.addEventListener("blur", () => this.releaseAll());
  }

  private releaseAll(): void {
    for (const note of this.qwertyDown.values()) this.noteOff(note);
    this.qwertyDown.clear();
  }

  private whiteCount(): number {
    return this.octaves * 7 + 1;
  }

  private keyRect(note: number): Rect {
    const r = this.rect;
    const ww = r.w / this.whiteCount();
    const rel = note - this.low;
    const oct = Math.floor(rel / 12);
    const pc = ((rel % 12) + 12) % 12;
    const whiteIndex = [0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6][pc] + oct * 7;
    if (kBlack.has(pc)) {
      const bw = ww * 0.62;
      return new Rect(r.x + (whiteIndex + 1) * ww - bw / 2, r.y, bw, r.h * 0.6);
    }
    return new Rect(r.x + whiteIndex * ww + 1.5, r.y, ww - 3, r.h);
  }

  private high(): number {
    return this.low + this.octaves * 12;
  }

  private noteAt(p: { x: number; y: number }): number {
    for (let n = this.low; n <= this.high(); n++) if (kBlack.has(n % 12) && this.keyRect(n).contains(p)) return n;
    for (let n = this.low; n <= this.high(); n++) if (!kBlack.has(n % 12) && this.keyRect(n).contains(p)) return n;
    return -1;
  }

  private sounding(): Map<number, number> {
    const m = new Map<number, number>();
    const f = ui.store.frame;
    if (f)
      for (let v = 0; v < f.layout.numVoices; v++) {
        const voice = f.voice(v);
        if (voice.active) m.set(voice.note, Math.max(m.get(voice.note) ?? 0, voice.held ? 1 : 0.2 + 0.6 * Math.min(1, voice.level)));
      }
    if (this.mouseNote >= 0) m.set(this.mouseNote, 1);
    return m;
  }

  override draw(g: Gfx): void {
    const t = theme();
    const on = this.sounding();
    for (let n = this.low; n <= this.high(); n++) {
      if (kBlack.has(n % 12)) continue;
      const r = this.keyRect(n);
      g.fill(r, t.ink, 0.16);
      const a = on.get(n);
      if (a) g.fill(r, t.panel.base, a);
      if (n % 12 === 0) g.text(`c${Math.floor(n / 12) - 1}`, r.cx, r.b - 8, { size: "small", align: "center", color: a ? t.bg : t.ink, alpha: a ? 1 : 0.4 });
    }
    for (let n = this.low; n <= this.high(); n++) {
      if (!kBlack.has(n % 12)) continue;
      const r = this.keyRect(n);
      g.fill(r.expand(1.5, 0), t.bg);
      g.fill(r, t.ink, 0.05);
      const a = on.get(n);
      if (a) g.fill(r, t.panel.base, a);
    }
    // Range the computer keyboard plays (a = c, z/x shift it)
    const start = (this.qwertyOctave + 1) * 12;
    if (start >= this.low && start <= this.high()) {
      const ww = this.rect.w / this.whiteCount();
      const x0 = this.keyRect(start).x;
      const x1 = Math.min(this.rect.r, x0 + ww * 11 - 3);
      g.fill(new Rect(x0, this.rect.b + 5, x1 - x0, metrics.stroke), t.ink, 0.3);
    }
  }

  private noteOn(note: number, velocity: number): void {
    ui.store.sendMidi([0x90, note, Math.max(1, Math.min(127, Math.round(velocity * 127)))]);
  }

  private noteOff(note: number): void {
    ui.store.sendMidi([0x80, note, 0]);
  }

  override onPointerDown(e: PointerInfo): boolean {
    if (e.button !== 0) return false;
    const n = this.noteAt(e);
    if (n < 0) return false;
    this.mouseNote = n;
    const r = this.keyRect(n);
    this.noteOn(n, 0.35 + 0.65 * ((e.y - r.y) / r.h));
    return true;
  }

  override onPointerMove(e: PointerInfo): void {
    const n = this.noteAt(e);
    if (n < 0 || n === this.mouseNote) return;
    if (this.mouseNote >= 0) this.noteOff(this.mouseNote);
    this.mouseNote = n;
    this.noteOn(n, 0.75);
  }

  override onPointerUp(): void {
    if (this.mouseNote >= 0) this.noteOff(this.mouseNote);
    this.mouseNote = -1;
  }

  private key(e: KeyboardEvent, down: boolean): void {
    if (e.metaKey || e.ctrlKey || e.altKey || root().isEditingText()) return;
    const k = e.key.toLowerCase();
    if (down && !e.repeat && (k === "z" || k === "x")) {
      this.qwertyOctave = Math.max(1, Math.min(7, this.qwertyOctave + (k === "z" ? -1 : 1)));
      root().invalidate();
      return;
    }
    const i = kQwerty.indexOf(k);
    if (i < 0) return;
    if (down) {
      if (e.repeat || this.qwertyDown.has(k)) return;
      const note = (this.qwertyOctave + 1) * 12 + i;
      this.qwertyDown.set(k, note);
      this.noteOn(note, 0.8);
    } else {
      const note = this.qwertyDown.get(k);
      if (note === undefined) return;
      this.qwertyDown.delete(k);
      this.noteOff(note);
    }
  }
}
