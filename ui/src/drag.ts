import { kFine } from './control';
import { toUnits } from './svg';

export interface Drag {
  x: number;
  y: number;
  dx: number; // since the last call, slowed down while shift is held
  dy: number; // upwards is positive
}

/**
 * Calls press when the pointer goes down on an element. If that returns a function it
 * gets every movement until the pointer is released, then `release`.
 */
export function onDrag(el: Element, press: (x: number, y: number, e: PointerEvent) => ((d: Drag) => void) | void, release?: (moved: boolean) => void): void {
  el.addEventListener('pointerdown', (event) => {
    const e = event as PointerEvent;
    if (e.button !== 0) return;
    let [lastX, lastY] = toUnits(e);
    const move = press(lastX, lastY, e);
    if (!move) return;
    el.setPointerCapture(e.pointerId);
    let moved = false;

    const moving = (event: Event) => {
      const m = event as PointerEvent;
      const [x, y] = toUnits(m);
      const fine = m.shiftKey ? kFine : 1;
      if (x === lastX && y === lastY) return;
      moved = true;
      move({ x, y, dx: (x - lastX) * fine, dy: (lastY - y) * fine });
      lastX = x;
      lastY = y;
    };
    const up = () => {
      el.removeEventListener('pointermove', moving);
      el.removeEventListener('pointerup', up);
      el.removeEventListener('pointercancel', up);
      release?.(moved);
    };
    el.addEventListener('pointermove', moving);
    el.addEventListener('pointerup', up);
    el.addEventListener('pointercancel', up);
  });
}
