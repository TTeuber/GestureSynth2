// Play: the arpeggiator, and how notes become voices (polyphony, glide,
// bend, MPE, response curves).

import { PenDot, Picker, Stepper, Toggle } from "../controls/basic";
import { ArpView, CurveView, VoiceLights } from "../controls/play-views";
import { Tile } from "../controls/tile";
import { Page } from "../panels/layout";

export function playPage(): Page {
  const p = new Page();

  // Arpeggiator
  p.put(new Toggle("arpOn", "arpeggiator"), 40, 84, 200, 30);
  p.put(new Toggle("arpLatch", "hold"), 260, 84, 120, 30);
  p.put(new ArpView(), 40, 130, 700, 236);
  p.put(new Picker("arpMode"), 40, 400, 700, 70);
  p.put(new Picker("arpRate"), 40, 500, 420, 70);
  p.put(new Stepper("arpOctaves", "octaves"), 520, 500, 120, 70);
  // Clocks the arp, synced lfos and delay when the host isn't playing
  p.put(new PenDot("tempo", "tempo when the host is stopped"), 40, 610, 260, 50);

  // Voices
  p.put(new Stepper("polyphony"), 820, 84, 120, 70);
  p.put(new Picker("voiceMode"), 990, 84, 300, 70);
  p.put(new Tile("glide"), 820, 196, 80, 170);
  p.put(new Stepper("bendRange", "bend range"), 940, 196, 130, 70);
  p.put(new Toggle("mpeOn", "mpe"), 1110, 196, 120, 30);
  p.put(new Stepper("mpeBendRange", "mpe bend"), 1110, 250, 130, 70);

  p.put(new CurveView("velCurve", "velocity curve"), 820, 410, 220, 190);
  p.put(new CurveView("keyCurve", "key curve"), 1080, 410, 220, 190);
  p.put(new VoiceLights(), 1340, 440, 220, 40);
  return p;
}
