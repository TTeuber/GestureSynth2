// Voice: the sound itself. Pictures across the top (oscillator, sub, noise,
// filter, amp envelope), the amounts that shape them underneath.

import { Picker, PenDot, Stepper } from "../controls/basic";
import { EnvView } from "../controls/env-view";
import { FilterView, HpfHandle, NoiseView, SubView, UnisonView, VibratoView, WaveView } from "../controls/pictures";
import { Tile } from "../controls/tile";
import { Page } from "../panels/layout";

export function voicePage(): Page {
  const p = new Page();

  // Pictures
  const y = 96;
  const h = 236;
  p.put(new WaveView(), 40, y, 260, h);
  p.put(new SubView(), 330, y, 150, h);
  p.put(new NoiseView(), 510, y, 150, h);
  const filter = p.put(new FilterView(), 690, y, 520, h);
  p.put(new HpfHandle(filter), 690, y, 520, h);
  p.put(new EnvView(0, "amp"), 1240, y, 320, h);

  // Switches and secondary amounts under them
  const sy = 368;
  p.put(new Picker("oscRange"), 40, sy, 260, 70);
  p.put(new Picker("subOctave"), 330, sy, 150, 70);
  p.put(new Picker("filterType"), 690, sy, 120, 70);
  p.put(new PenDot("filterKey", "key track"), 850, sy, 160, 50);
  p.put(new PenDot("ampVel", "velocity"), 1240, sy, 160, 50);

  // Amounts
  const ty = 456;
  const th = 170;
  p.put(new Tile("oscLevel"), 40, ty, 80, th);
  p.put(new Tile("oscTune"), 140, ty, 80, th);
  p.put(new Tile("oscFine"), 240, ty, 80, th);
  p.put(new UnisonView(), 370, ty, 220, th);
  p.put(new VibratoView(), 640, ty, 220, th);
  p.put(new Tile("drive"), 910, ty, 80, th);
  p.put(new Tile("pan"), 1380, ty, 80, th);
  p.put(new Tile("master"), 1480, ty, 80, th);

  const dy = 650;
  p.put(new PenDot("drift", "analog drift"), 40, dy, 180, 50);
  p.put(new Stepper("uniVoices", "unison voices"), 370, dy, 130, 70);
  p.put(new PenDot("vibDelay", "vibrato delay"), 640, dy, 180, 50);
  return p;
}
