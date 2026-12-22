// Fader and meter scales
const P: [number, number][] = [[12, 1], [6, 0.875], [0, 0.75], [-5, 0.64], [-10, 0.53], [-20, 0.35], [-30, 0.22], [-40, 0.135], [-60, 0.05], [-144, 0]];
export function dbToPos(d: number) { if (d >= 12) return 1; for (let i = 1; i < P.length; i++) if (d >= P[i][0]) { const [a, x] = P[i], [b, y] = P[i - 1]; return x + ((y - x) * (d - a)) / (b - a); } return 0; }
export function posToDb(p: number) { if (p <= 0) return -144; for (let i = 1; i < P.length; i++) if (p >= P[i][1]) { const [a, x] = P[i], [b, y] = P[i - 1]; return Math.min(12, a + ((b - a) * (p - x)) / (y - x)); } return -144; }
export const TICKS = [12, 6, 0, -5, -10, -20, -30, -40, -60];
export type MeterType = 'peak' | 'rms' | 'vu' | 'k20' | 'k14' | 'k12'; export const METERS: [MeterType, string][] = [['peak', 'Peak'], ['rms', 'RMS with peak'], ['vu', 'VU (0 = -18 dBFS)'], ['k20', 'K-20'], ['k14', 'K-14'], ['k12', 'K-12']];
/** maps dBFS to 0..1 of the meter; `ref` is the dBFS level shown as 0 */
export const meterRef = (t: MeterType) => (t === 'vu' ? -18 : t === 'k20' ? -20 : t === 'k14' ? -14 : t === 'k12' ? -12 : 0);
export const meterPos = (dbfs: number, t: MeterType) => { const r = meterRef(t); if (t === 'vu') return Math.min(1, Math.max(0, (dbfs - r + 23) / 26)); if (r) return Math.min(1, Math.max(0, (dbfs - r + 40) / (40 - r))); return dbfs <= -60 ? 0 : dbfs >= 0 ? 1 : dbfs > -20 ? 0.6 + (dbfs + 20) / 50 : ((dbfs + 60) / 40) * 0.6; };
export const fmtDb = (d: number) => (d <= -143 ? '-∞' : `${d > 0 ? '+' : ''}${d.toFixed(1)}`);
export const parseDb = (s: string) => { if (/^\s*-?\s*(∞|inf|oo)/i.test(s)) return -144; const n = parseFloat(s.replace('−', '-')); return Number.isFinite(n) ? Math.min(12, Math.max(-144, n)) : null; };
export const fmtPan = (v: number) => (Math.abs(v) < 0.005 ? 'C' : `${v < 0 ? 'L' : 'R'}${Math.round(Math.abs(v) * 100)}`);
