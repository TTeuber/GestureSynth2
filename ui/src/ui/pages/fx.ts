// Fx: chorus, tape delay and reverb, left to right in signal order.

import { PenDot, Toggle } from "../controls/basic";
import { ChorusView, DelayView, ReverbView } from "../controls/fx-views";
import { Tile } from "../controls/tile";
import { Page, Switcher } from "../panels/layout";
import { ui } from "../state";

function tiles(p: Page, keys: [string, string?][], x: number, y: number, onKey: string): void {
  keys.forEach(([key, label], i) => {
    const t = p.put(new Tile(key, label), x + i * 100, y, 80, 170);
    t.activeWhen = () => ui.store.plain(onKey) >= 0.5;
  });
}

export function fxPage(): Page {
  const p = new Page();
  const ty = 84;
  const py = 130;
  const ph = 256;
  const ky = 436;

  // Chorus
  p.put(new Toggle("chorusOn"), 40, ty, 140, 30);
  p.put(new ChorusView(), 40, py, 400, ph);
  tiles(p, [["chorusMix"]], 40, ky, "chorusOn");

  // Delay: the time axis is free milliseconds or a note division
  p.put(new Toggle("delayOn"), 480, ty, 120, 30);
  p.put(new Toggle("delaySync", "tempo sync"), 620, ty, 150, 30);
  p.put(new Toggle("delayPingPong"), 790, ty, 150, 30);
  const views = p.put(new Switcher(() => (ui.store.plain("delaySync") >= 0.5 ? 1 : 0)), 480, py, 580, ph);
  views.add(new DelayView("delayTime"));
  views.add(new DelayView("delayDiv"));
  tiles(
    p,
    [
      ["delayMix"],
      ["delayTone"],
      ["delayLowCut"],
      ["delayDrive"],
      ["delayWow"],
      ["delayWowRate", "rate"],
    ],
    480,
    ky,
    "delayOn",
  );

  // Reverb
  p.put(new Toggle("reverbOn"), 1100, ty, 140, 30);
  p.put(new ReverbView(), 1100, py, 460, ph);
  tiles(p, [["reverbMix"], ["reverbDamp"], ["reverbLowCut"], ["reverbMod"]], 1100, ky, "reverbOn");
  const pre = p.put(new PenDot("reverbPreDelay", "pre-delay"), 1100, ky + 210, 180, 50);
  pre.activeWhen = () => ui.store.plain("reverbOn") >= 0.5;
  return p;
}
