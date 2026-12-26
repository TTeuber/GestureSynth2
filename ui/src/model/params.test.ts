import { describe, expect, it } from "vitest";
import specJson from "../mock/spec.json";
import type { ParamSpec } from "./types";
import { bendCurve, formatValue, isBipolarRange, parseValue, snapNorm, toNorm, toPlain } from "./params";

const specs = specJson as ParamSpec[];
const byKey = (k: string) => {
  const s = specs.find((p) => p.key === k);
  if (!s) throw new Error(`no param ${k}`);
  return s;
};

describe("parameter maths", () => {
  it("round-trips every parameter through norm", () => {
    for (const s of specs) {
      for (const n of [0, 0.13, 0.5, 0.77, 1]) {
        const plain = toPlain(s, n);
        expect(toPlain(s, toNorm(s, plain))).toBeCloseTo(plain, 4);
      }
    }
  });

  it("maps log ranges geometrically", () => {
    const cutoff = byKey("cutoff");
    const mid = toPlain(cutoff, 0.5);
    expect(mid).toBeCloseTo(Math.sqrt(cutoff.min * cutoff.max), 3);
  });

  it("snaps discrete parameters to steps", () => {
    const voices = byKey("polyphony");
    const snapped = snapNorm(voices, 0.51);
    expect(Number.isInteger(toPlain(voices, snapped))).toBe(true);
  });

  it("treats dB levels as unipolar and pan as bipolar", () => {
    expect(isBipolarRange(byKey("master"))).toBe(false);
    expect(isBipolarRange(byKey("pan"))).toBe(true);
  });

  it("bends curves without moving the end points", () => {
    for (const b of [-1, -0.3, 0, 0.4, 1]) {
      expect(bendCurve(0, b)).toBeCloseTo(0);
      expect(bendCurve(1, b)).toBeCloseTo(1);
    }
    expect(bendCurve(0.5, 1)).toBeGreaterThan(0.5);
    expect(bendCurve(0.5, -1)).toBeLessThan(0.5);
  });
});

describe("text", () => {
  it("formats tersely", () => {
    expect(formatValue(byKey("cutoff"), 12000)).toBe("12k");
    expect(formatValue(byKey("cutoff"), 1500)).toBe("1.5k");
    expect(formatValue(byKey("master"), -6)).toBe("-6.0");
    expect(formatValue(byKey("voiceMode"), 1)).toBe("mono");
  });

  it("parses what people type", () => {
    expect(parseValue(byKey("cutoff"), "2.5k")).toBeCloseTo(2500);
    expect(parseValue(byKey("voiceMode"), "Legato")).toBe(2);
    expect(parseValue(byKey("cutoff"), "loud")).toBeNull();
  });
});
