export interface Pt {
  x: number;
  y: number;
}

export class Rect {
  constructor(
    public x = 0,
    public y = 0,
    public w = 0,
    public h = 0,
  ) {}

  get r(): number {
    return this.x + this.w;
  }
  get b(): number {
    return this.y + this.h;
  }
  get cx(): number {
    return this.x + this.w / 2;
  }
  get cy(): number {
    return this.y + this.h / 2;
  }

  contains(p: Pt): boolean {
    return p.x >= this.x && p.x < this.r && p.y >= this.y && p.y < this.b;
  }

  inset(dx: number, dy = dx): Rect {
    return new Rect(this.x + dx, this.y + dy, Math.max(0, this.w - 2 * dx), Math.max(0, this.h - 2 * dy));
  }

  expand(dx: number, dy = dx): Rect {
    return new Rect(this.x - dx, this.y - dy, this.w + 2 * dx, this.h + 2 * dy);
  }

  translate(dx: number, dy: number): Rect {
    return new Rect(this.x + dx, this.y + dy, this.w, this.h);
  }

  top(h: number): Rect {
    return new Rect(this.x, this.y, this.w, Math.min(h, this.h));
  }
  bottom(h: number): Rect {
    return new Rect(this.x, this.b - h, this.w, Math.min(h, this.h));
  }
  left(w: number): Rect {
    return new Rect(this.x, this.y, Math.min(w, this.w), this.h);
  }
  right(w: number): Rect {
    return new Rect(this.r - w, this.y, Math.min(w, this.w), this.h);
  }

  withTrimmedTop(h: number): Rect {
    return new Rect(this.x, this.y + h, this.w, Math.max(0, this.h - h));
  }
  withTrimmedBottom(h: number): Rect {
    return new Rect(this.x, this.y, this.w, Math.max(0, this.h - h));
  }
  withTrimmedLeft(w: number): Rect {
    return new Rect(this.x + w, this.y, Math.max(0, this.w - w), this.h);
  }
  withTrimmedRight(w: number): Rect {
    return new Rect(this.x, this.y, Math.max(0, this.w - w), this.h);
  }

  /** Split horizontally into columns with the given relative weights and gap */
  columns(weights: number[], gap = 0): Rect[] {
    const total = weights.reduce((a, b) => a + b, 0);
    const avail = this.w - gap * (weights.length - 1);
    let x = this.x;
    return weights.map((wt) => {
      const w = (avail * wt) / total;
      const r = new Rect(x, this.y, w, this.h);
      x += w + gap;
      return r;
    });
  }

  rows(weights: number[], gap = 0): Rect[] {
    const total = weights.reduce((a, b) => a + b, 0);
    const avail = this.h - gap * (weights.length - 1);
    let y = this.y;
    return weights.map((wt) => {
      const h = (avail * wt) / total;
      const r = new Rect(this.x, y, this.w, h);
      y += h + gap;
      return r;
    });
  }
}
