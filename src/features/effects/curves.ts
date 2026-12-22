// The analogue curves the equalisers are designed to follow. Drawn in the interface and used as the reference in tests.
const ORD = [1, 2, 3, 4, 6, 8];
/** gain in dB of one band at f. types: bell, low shelf, high shelf, notch, band pass */
export function bandDb(type: number, f0: number, gain: number, Q: number, f: number): number {
  const A = 10 ** (gain / 40), r = Math.sqrt(A), x = f / f0; let n = [1, A / Q, 1], d = [1, 1 / (A * Q), 1];
  if (type === 1) { n = [A, (A * r) / Q, A * A]; d = [A, r / Q, 1]; } else if (type === 2) { n = [A * A, (A * r) / Q, A]; d = [1, r / Q, A]; } else if (type === 3) { n = [1, 0, 1]; d = [1, 1 / Q, 1]; } else if (type === 4) { n = [0, 1 / Q, 0]; d = [1, 1 / Q, 1]; }
  const m = (c: number[]) => (c[2] - c[0] * x * x) ** 2 + (c[1] * x) ** 2; return 10 * Math.log10(Math.max(m(n), 1e-12) / m(d));
}
export const cutDb = (hp: boolean, f0: number, slope: number, f: number) => -10 * Math.log10(1 + (hp ? f0 / f : f / f0) ** (2 * ORD[Math.round(slope)]));
/** whole curve for the parametric and linear phase EQ parameter layout */
export function idealCurve(p: number[], f: number): number { let s = p[46] ?? 0; for (let b = 0; b < 8; b++) { const i = b * 5; if (p[i] > 0.5) s += bandDb(Math.round(p[i + 1]), p[i + 2], p[i + 3], p[i + 4], f); } if (p[40] > 0.5) s += cutDb(true, p[41], p[42], f); if (p[43] > 0.5) s += cutDb(false, p[44], p[45], f); return s; }
export function compDb(x: number, thr: number, ratio: number, knee: number) { const k = 1 / (ratio >= 20 ? 1e4 : ratio) - 1, d = x - thr; return x + (knee > 0 && 2 * Math.abs(d) < knee ? (k * (d + knee / 2) ** 2) / (2 * knee) : d > 0 ? k * d : 0); }
