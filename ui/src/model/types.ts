// Shapes of the data exchanged with the plugin (see source/plugin/UiBridge.cpp)

export type ParamKind = "float" | "int" | "bool" | "choice";
export type ParamMapping = "linear" | "log" | "pow";
export type ModScope = "none" | "voice" | "global";

export interface ParamSpec {
  key: string;
  index: number;
  name: string;
  label: string;
  group: string;
  kind: ParamKind;
  min: number;
  max: number;
  def: number;
  mapping: ParamMapping;
  curve: number;
  unit: string;
  mod: ModScope;
  choices: string[];
}

export interface SourceSpec {
  key: string;
  label: string;
  bipolar: boolean;
  perVoice: boolean;
}

export interface Routing {
  src: string;
  dst: string;
  depth: number;
  bipolar: boolean;
  bypass: boolean;
}

/** x in [0,1], y in [-1,1], curve (bend of the segment starting here) in [-1,1] */
export type LfoPoint = [number, number, number];

export interface FrameLayout {
  size: number;
  live: number;
  source: number;
  lfoPhase: number;
  voices: number;
  voiceStride: number;
  numVoices: number;
  scope: number;
  scopeSize: number;
}

export interface PresetInfo {
  /** "factory/<name>" or "user/<file name>" */
  id: string;
  name: string;
  category: string;
  factory: boolean;
}

export interface PresetsPayload {
  list: PresetInfo[];
  current: { id: string; name: string };
}

/** A .gs2preset file (see source/plugin/Presets.h). Values are plain, not normalised. */
export interface PresetFile {
  format?: string;
  version?: number;
  name: string;
  category: string;
  params?: Record<string, number>;
  mods?: { src: string; dst: string; depth: number; bipolar?: boolean; bypass?: boolean }[];
  lfos?: LfoPoint[][];
}

/** MIDI learn: which parameter is waiting for a controller, and controller number -> parameter key */
export interface MidiMapPayload {
  learning: string | null;
  map: Record<string, string>;
}

export interface InitPayload {
  product: string;
  version: string;
  params: ParamSpec[];
  sources: SourceSpec[];
  frameLayout: FrameLayout;
  values: Record<string, number>;
  mods: Routing[];
  lfos: LfoPoint[][];
  presets?: PresetsPayload;
  midiMap?: MidiMapPayload;
}

export type UiMessage =
  | { t: "hello" }
  | { t: "set"; key: string; v: number }
  | { t: "begin"; key: string }
  | { t: "end"; key: string }
  | { t: "mod"; op: "begin" | "clear" }
  | { t: "mod"; op: "depth"; src: string; dst: string; depth: number }
  | { t: "mod"; op: "remove"; src: string; dst: string }
  | { t: "mod"; op: "bipolar" | "bypass"; src: string; dst: string; value: boolean }
  | { t: "lfoShape"; lfo: number; points: LfoPoint[]; newTransaction: boolean }
  | { t: "midi"; bytes: number[] }
  | { t: "loadPreset"; id: string }
  | { t: "initPreset" }
  | { t: "savePreset"; name: string }
  | { t: "deletePreset"; id: string }
  | { t: "revealPresets" }
  | { t: "midiLearn"; key: string }
  | { t: "midiLearnCancel" }
  | { t: "midiForget"; key: string }
  | { t: "undo" }
  | { t: "redo" }
  | { t: "resize"; w: number; h: number }
  | { t: "log"; msg: string };

export interface BackendEvents {
  init: InitPayload;
  values: Record<string, number>;
  mods: Routing[];
  lfos: LfoPoint[][];
  presets: PresetsPayload;
  midiMap: MidiMapPayload;
  frame: string; // base64 packed Float32Array
}
