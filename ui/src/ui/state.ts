// UI-only state shared across the panel (not part of the patch)

import type { Store } from "../model/store";

export type PageKey = "voice" | "fx" | "arp" | "matrix";

class UiState {
  store!: Store;
  page: PageKey = "voice";
  /** Source whose routings are being shown/edited ("routing view"), if any */
  selectedSource: string | null = null;
  /** Modulator shown in the editor strip */
  editorSource = "lfo1";
  /** Source the pointer is over (previews its routings) */
  hoverSource: string | null = null;

  /** Source whose routings should be highlighted right now */
  focusSource(): string | null {
    return this.selectedSource ?? this.hoverSource;
  }
}

export const ui = new UiState();
