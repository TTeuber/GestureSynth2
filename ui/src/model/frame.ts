// Decoded telemetry frame from the engine (see UiBridge::sendFrame)

import type { FrameLayout } from "./types";

export interface VoiceView {
  note: number;
  active: boolean;
  held: boolean;
  level: number;
  pitchHz: number;
  /** env index -> [stage, progress, value]; stage 0 idle, 1 atk, 2 dec, 3 sus, 4 rel */
  env: [number, number, number][];
  lfoPhase: number[];
}

export class Frame {
  constructor(
    readonly data: Float32Array,
    readonly layout: FrameLayout,
  ) {}

  get counter(): number {
    return this.data[0];
  }
  get activeVoices(): number {
    return this.data[1];
  }
  get newestVoice(): number {
    return this.data[2];
  }
  get scopeHz(): number {
    return this.data[3];
  }
  get peakL(): number {
    return this.data[4];
  }
  get peakR(): number {
    return this.data[5];
  }
  get bpm(): number {
    return this.data[6];
  }
  get arpNote(): number {
    return this.data[7];
  }

  live(paramIndex: number): number {
    return this.data[this.layout.live + paramIndex];
  }

  source(sourceIndex: number): number {
    return this.data[this.layout.source + sourceIndex];
  }

  lfoPhase(lfo: number): number {
    return this.data[this.layout.lfoPhase + lfo];
  }

  voice(v: number): VoiceView {
    const o = this.layout.voices + v * this.layout.voiceStride;
    const d = this.data;
    const env: [number, number, number][] = [];
    for (let e = 0; e < 4; e++) env.push([d[o + 5 + e * 3], d[o + 6 + e * 3], d[o + 7 + e * 3]]);
    const lfoPhase: number[] = [];
    for (let l = 0; l < 4; l++) lfoPhase.push(d[o + 17 + l]);
    return { note: d[o], active: d[o + 1] > 0.5, held: d[o + 2] > 0.5, level: d[o + 3], pitchHz: d[o + 4], env, lfoPhase };
  }

  scope(): Float32Array {
    return this.data.subarray(this.layout.scope, this.layout.scope + this.layout.scopeSize);
  }
}

export function decodeFrame(base64: string, layout: FrameLayout): Frame | null {
  const bin = atob(base64);
  const bytes = new Uint8Array(bin.length);
  for (let i = 0; i < bin.length; i++) bytes[i] = bin.charCodeAt(i);
  if (bytes.length < layout.size * 4) return null;
  return new Frame(new Float32Array(bytes.buffer, 0, layout.size), layout);
}
