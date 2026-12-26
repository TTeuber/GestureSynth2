// Pictures for the play page: the arpeggiator's steps, the voices in use,
// and response curves (velocity, key).

import { bendCurve } from "../../model/params";
import { metrics, theme } from "../../theme/tokens";
import { Gfx } from "../core/gfx";
import { Rect } from "../core/geom";
import { Node } from "../core/node";
import { ui } from "../state";
import { Picture } from "./pictures";

/** Arp steps: bar length = gate, every second step pushed late by swing. Heights follow the notes played. */
export class ArpView extends Picture {
  private history: number[] = [];
  private last = -1;
  private counter = 0;

  constructor() {
    super("arpSwing", "arpGate", "arp");
    this.activeWhen = () => this.store.plain("arpOn") >= 0.5;
  }

  private track(): void {
    const note = this.store.frame?.arpNote ?? -1;
    if (note !== this.last) {
      this.last = note;
      if (note >= 0) {
        this.history.push(note);
        if (this.history.length > 8) this.history.shift();
        this.counter++;
      }
    }
  }

  drawPicture(g: Gfx, b: Rect): void {
    this.track();
    const steps = 8;
    const gate = this.store.livePlain("arpGate");
    const swing = this.store.plain("arpSwing");
    const pair = (b.w / steps) * 2;
    const first = pair * (0.5 + swing / 3);
    const notes = this.history.length ? this.history : [0, 4, 7, 12, 7, 4, 0, 4].map((n) => 60 + n);
    const lo = Math.min(...notes);
    const hi = Math.max(...notes, lo + 12);
    const playing = this.store.plain("arpOn") >= 0.5 && (this.store.frame?.arpNote ?? -1) >= 0;
    const current = playing ? (this.counter - 1) % steps : -1;
    for (let i = 0; i < steps; i++) {
      const p = Math.floor(i / 2);
      const x = b.x + p * pair + (i % 2 === 0 ? 0 : first);
      const len = (i % 2 === 0 ? first : pair - first) * gate;
      const note = notes[i % notes.length];
      const y = b.b - 8 - ((note - lo) / (hi - lo)) * (b.h - 24);
      const on = i === (current + steps) % steps && playing;
      g.fill(new Rect(x, y - 10, Math.max(metrics.stroke, len - 2), 10), this.ink(), on ? 1 : 0.5);
    }
  }
}

/** One square per voice: filled while sounding, brighter while held */
export class VoiceLights extends Node {
  override draw(g: Gfx): void {
    const f = ui.store.frame;
    const n = 16;
    const size = 16;
    const gap = (this.rect.w - n * size) / (n - 1);
    const t = theme();
    const poly = Math.round(ui.store.plain("polyphony"));
    for (let v = 0; v < n; v++) {
      const r = new Rect(this.rect.x + v * (size + gap), this.rect.y, size, size);
      const voice = f?.voice(v);
      if (voice?.active) g.fill(r, t.panel.base, voice.held ? 1 : 0.25 + 0.6 * Math.min(1, voice.level));
      else g.strokeRect(r, t.ink, v < poly ? 0.35 : 0.12);
    }
    g.text("voices in use", this.rect.x, this.rect.y + size + 24, { size: "small", alpha: metrics.opacity.readout });
  }
}

/** A response curve: vertical drag bends it */
export class CurveView extends Picture {
  constructor(key: string, label: string) {
    super(key, null, label);
  }

  drawPicture(g: Gfx, b: Rect): void {
    const bend = this.store.plain(this.yKey!);
    const n = 60;
    const xs = new Float32Array(n);
    const ys = new Float32Array(n);
    for (let i = 0; i < n; i++) {
      const t = i / (n - 1);
      xs[i] = b.x + t * b.w;
      ys[i] = b.b - bendCurve(t, bend) * b.h;
    }
    g.fill(new Rect(b.x, b.b - 1, b.w, 2), theme().ink, metrics.opacity.track);
    this.trace(g, xs, ys, b.b);
  }
}
