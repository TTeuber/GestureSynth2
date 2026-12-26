import type { BackendEvents, UiMessage } from "../model/types";

export type EventName = keyof BackendEvents;

export interface Backend {
  readonly isMock: boolean;
  send(message: UiMessage): void;
  on<E extends EventName>(event: E, handler: (payload: BackendEvents[E]) => void): void;
}

interface JuceBackendApi {
  emitEvent(eventId: string, object: unknown): void;
  addEventListener(eventId: string, fn: (object: unknown) => void): unknown;
}

declare global {
  interface Window {
    __JUCE__?: { backend: JuceBackendApi };
  }
}

/** Talks to the plugin through JUCE's WebView native integration */
export class JuceBackend implements Backend {
  readonly isMock = false;
  constructor(private readonly api: JuceBackendApi) {}

  send(message: UiMessage): void {
    this.api.emitEvent("gs", message);
  }

  on<E extends EventName>(event: E, handler: (payload: BackendEvents[E]) => void): void {
    this.api.addEventListener(event, (payload) => handler(payload as BackendEvents[E]));
  }
}

export async function createBackend(): Promise<Backend> {
  const api = window.__JUCE__?.backend;
  if (api) return new JuceBackend(api);
  // Running in a normal browser (npm run dev): simulate the engine
  const { MockBackend } = await import("./mock");
  return new MockBackend();
}
