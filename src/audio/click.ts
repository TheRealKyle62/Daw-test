// The metronome. Runs in the audio worklet; no DOM. It is never part of a bounce.
import { posAt, untilWrap } from './clips';
export const CLICK_SOUNDS = ['Beep', 'Wood block', 'Sticks', 'Cowbell', 'Closed hat'];
/** accent Hz, beat Hz, second partial ratio, its level, noise level, decay ms */
const S: [number, number, number, number, number, number][] = [[1760, 1175, 1, 0, 0, 12], [1250, 890, 2.71, 0.5, 0.05, 9], [2900, 2300, 1.62, 0.6, 0.6, 5], [845, 587, 1.504, 0.8, 0, 45], [9000, 7000, 1.31, 0.4, 1, 14]];
export class Click {
  on = false; beats: Float64Array = new Float64Array(0); gain = 0.4; sound = 0; accent = true; /** track it plays through, or null for straight to the speakers */ to: string | null = null; /** beats counted in, in samples */ countIn = 0;
  private i = 0; private next = NaN; private env = 0; private ph = 0; private f = 1000; private s = S[0]; private r = 1; constructor(private sr: number) {}
  set(m: { on: boolean; beats: Float64Array; gain: number; sound?: number; accent?: boolean; to?: string | null }) { this.on = m.on; this.beats = m.beats; this.gain = m.gain; this.sound = m.sound ?? 0; this.accent = m.accent !== false; this.to = m.to ?? null; this.next = NaN; }
  private seek(p: number) { let a = 0, b = this.beats.length / 2; while (a < b) { const m = (a + b) >> 1; if (this.beats[m * 2] < p) a = m + 1; else b = m; } this.i = a; }
  get busy() { return this.on || this.env > 1e-4; }
  /** Adds n samples. k counts samples in playing order from the start, negative during the count-in or while the mix is still on its way. */
  play(k: number, n: number, loop: { start: number; ls: number; le: number }, L: Float32Array, R: Float32Array, at: number) { while (n > 0) { const p = k < 0 ? loop.start + k : posAt(k, loop.start, loop.ls, loop.le), m = Math.min(n, k < 0 ? -k : untilWrap(p, loop.start, loop.ls, loop.le)); if (p !== this.next) this.seek(p); this.part(p, m, L, R, at, k < 0 ? k >= -this.countIn : this.on); this.next = p + m; k += m; n -= m; at += m; } }
  /** lets the last one ring out */ tail(n: number, L: Float32Array, R: Float32Array, at: number) { this.next = NaN; if (this.env > 1e-4) this.ring(0, n, L, R, at); }
  private part(p: number, n: number, L: Float32Array, R: Float32Array, at: number, on: boolean) { let from = 0; while (this.i * 2 < this.beats.length && this.beats[this.i * 2] < p + n) { const j = this.beats[this.i * 2] - p; if (on && j >= 0) { this.ring(from, j, L, R, at); from = j; this.s = S[this.sound] ?? S[0]; this.env = 1; this.ph = 0; this.r = 0x2545f491; this.f = this.accent && this.beats[this.i * 2 + 1] ? this.s[0] : this.s[1]; } this.i++; } this.ring(from, n, L, R, at); }
  private ring(a: number, b: number, L: Float32Array, R: Float32Array, at: number) { if (this.env <= 1e-4) return; const [, , q, lv, nz, ms] = this.s, d = Math.exp(-1 / (ms * 0.001 * this.sr)), w = (2 * Math.PI * this.f) / this.sr, g = this.gain / (1 + lv * 0.5 + nz * 0.5); for (let i = a; i < b && this.env > 1e-4; i++) { let v = Math.sin(this.ph); if (lv) v += lv * Math.sin(this.ph * q); if (nz) { this.r ^= this.r << 13; this.r ^= this.r >>> 17; this.r ^= this.r << 5; v += (nz * (this.r | 0)) / 2147483648; } v *= this.env * g; this.ph += w; this.env *= d; L[at + i] += v; if (R !== L) R[at + i] += v; } }
}
