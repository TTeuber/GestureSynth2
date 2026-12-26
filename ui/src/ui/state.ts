// UI-only state shared across the panel (not part of the patch)

import type { Store } from "../model/store";
import { root } from "./core/root";

export type PageKey = "voice" | "mod" | "fx" | "play" | "routes";

class UiState {
  store!: Store;
  page: PageKey = "voice";
  /** Source whose routings are being shown/edited ("routing view"), if any */
  selectedSource: string | null = null;
  /** Envelope and LFO shown in the mod page editors */
  editorEnv = 1;
  editorLfo = 0;
  /** Source the pointer is over (previews its routings) */
  hoverSource: string | null = null;

  isDraggingSource(): boolean {
    return root().modDrag !== null;
  }

  /** Source whose routings should be highlighted right now */
  focusSource(): string | null {
    return this.selectedSource ?? this.hoverSource;
  }

  /**
   * Whether a control is drawn dimmed. While a source is being dragged, only
   * controls that can't take it dim; in the routing view (a source selected or
   * hovered), everything the source doesn't move dims.
   */
  dimmed(touchedBy: (source: string) => boolean, acceptsDrop: boolean): boolean {
    if (this.isDraggingSource()) return !acceptsDrop;
    const focus = this.focusSource();
    return focus !== null && !touchedBy(focus);
  }
}

export const ui = new UiState();
