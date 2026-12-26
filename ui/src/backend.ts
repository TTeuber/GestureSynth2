import type { Backend, Message } from './state';

// The link to the plugin. JUCE injects window.__JUCE__ before the page loads.

interface JuceBackend {
  emitEvent(id: string, payload: unknown): void;
  addEventListener(id: string, fn: (payload: unknown) => void): unknown;
}
declare global {
  interface Window {
    __JUCE__?: { backend: JuceBackend };
  }
}

export function pluginBackend(): Backend | null {
  const juce = window.__JUCE__?.backend;
  if (!juce) return null;
  return {
    send: (message: Message) => juce.emitEvent('gs', message),
    receive: (handler) => void juce.addEventListener('gs', handler),
  };
}
