// The only place that converts between samples, ticks, frames and text.
import { PPQ, type FrameRate, type MeterPoint, type Session, type TempoPoint } from './types';
type TM = { tempo: TempoPoint[]; meter: MeterPoint[]; sampleRate: number };
interface Seg { tick: number; sec: number; bpm: number; /** bpm change per tick */ k: number }
const cache = new WeakMap<TempoPoint[], Seg[]>();
function segs(tempo: TempoPoint[]): Seg[] {
  let s = cache.get(tempo); if (s) return s; s = []; let sec = 0;
  const p = tempo.length ? tempo : [{ tick: 0, bpm: 120 }];
  for (let i = 0; i < p.length; i++) { const a = p[i], b = p[i + 1]; const k = a.ramp && b && b.tick > a.tick ? (b.bpm - a.bpm) / (b.tick - a.tick) : 0; const g = { tick: a.tick, sec, bpm: a.bpm, k }; s.push(g); if (b) sec = segSec(g, b.tick); }
  cache.set(tempo, s); return s;
}
const segSec = (g: Seg, tick: number) => { const d = tick - g.tick, c = 60 / PPQ; return g.sec + (g.k ? (c / g.k) * Math.log((g.bpm + g.k * d) / g.bpm) : (c * d) / g.bpm); };
function find<T>(a: T[], f: (x: T) => boolean) { let i = a.length - 1; while (i > 0 && !f(a[i])) i--; return a[i]; }
export const tickToSec = (s: TM, tick: number) => segSec(find(segs(s.tempo), g => g.tick <= tick), tick);
export function secToTick(s: TM, sec: number) { const g = find(segs(s.tempo), x => x.sec <= sec), d = sec - g.sec; return g.tick + (g.k ? (g.bpm / g.k) * (Math.exp((d * g.k * PPQ) / 60) - 1) : (d * g.bpm * PPQ) / 60); }
export const tickToSample = (s: TM, tick: number) => Math.round(tickToSec(s, tick) * s.sampleRate);
export const sampleToTick = (s: TM, smp: number) => secToTick(s, smp / s.sampleRate);
export const bpmAt = (s: TM, tick: number) => { const g = find(segs(s.tempo), x => x.tick <= tick); return g.bpm + g.k * (tick - g.tick); };
interface MSeg { bar: number; tick: number; num: number; den: number; barTicks: number }
const mcache = new WeakMap<MeterPoint[], MSeg[]>();
export function meterSegs(m: MeterPoint[]): MSeg[] { let r = mcache.get(m); if (r) return r; r = []; const p = m.length ? m : [{ bar: 0, num: 4, den: 4 }]; let tick = 0; for (let i = 0; i < p.length; i++) { const barTicks = (p[i].num * PPQ * 4) / p[i].den; if (i) tick += (p[i].bar - p[i - 1].bar) * r[i - 1].barTicks; r.push({ ...p[i], tick, barTicks }); } mcache.set(m, r); return r; }
/** bar and beat are zero-based */
export function tickToBBT(s: TM, tick: number) { const g = find(meterSegs(s.meter), x => x.tick <= tick), d = tick - g.tick, bt = (PPQ * 4) / g.den; const bar = Math.floor(d / g.barTicks), r = d - bar * g.barTicks, beat = Math.floor(r / bt); return { bar: g.bar + bar, beat, tick: r - beat * bt, num: g.num, den: g.den }; }
export function bbtToTick(s: TM, bar: number, beat = 0, tick = 0) { const g = find(meterSegs(s.meter), x => x.bar <= bar); return g.tick + (bar - g.bar) * g.barTicks + (beat * PPQ * 4) / g.den + tick; }
export const fps = (r: FrameRate) => r.num / r.den;
/** exact: never accumulate rounded frame lengths */
export const frameToSample = (r: FrameRate, sr: number, f: number) => Math.round((f * r.den * sr) / r.num);
export const sampleToFrame = (r: FrameRate, sr: number, smp: number) => Math.floor((smp * r.num) / (r.den * sr) + 1e-6 + (r.num / (r.den * sr)) * 0.5);
const pad = (n: number, w = 2) => String(Math.trunc(n)).padStart(w, '0');
export function frameToTC(r: FrameRate, frame: number): string {
  const neg = frame < 0; let f = Math.abs(frame); const nom = Math.round(fps(r));
  if (r.drop) { const d = nom === 60 ? 4 : 2, per10 = nom * 600 - 9 * d, per1 = nom * 60 - d, t = Math.floor(f / per10), m = f % per10; f += 9 * d * t + (m >= d ? d * Math.floor((m - d) / per1) : 0); }
  const day = nom * 86400; f %= day;
  return (neg ? '-' : '') + `${pad(f / (nom * 3600))}:${pad((f / (nom * 60)) % 60)}:${pad((f / nom) % 60)}${r.drop ? ';' : ':'}${pad(f % nom)}`;
}
export function tcToFrame(r: FrameRate, tc: string): number | null {
  const p = tc.trim().split(/[:;.]/).map(Number); if (!p.length || p.some(n => !Number.isFinite(n))) return null; while (p.length < 4) p.unshift(0);
  const nom = Math.round(fps(r)), [h, m, s, f] = p; let n = (h * 3600 + m * 60 + s) * nom + f; if (r.drop) { const d = nom === 60 ? 4 : 2, tm = h * 60 + m; n -= d * (tm - Math.floor(tm / 10)); } return n;
}
export type TimeFormat = 'bars' | 'minsec' | 'tc' | 'samples' | 'feet';
export function formatTime(s: Session, smp: number, f: TimeFormat): string {
  if (f === 'samples') return Math.round(smp).toLocaleString('en-GB');
  if (f === 'bars') { const b = tickToBBT(s, sampleToTick(s, smp + 0.5) + 1e-6); /* a tick rounded down to a whole sample still reads as that tick */ return `${b.bar + 1}|${b.beat + 1}|${pad(b.tick, 3)}`; }
  if (f === 'tc') return frameToTC(s.frameRate, s.startFrame + sampleToFrame(s.frameRate, s.sampleRate, smp));
  if (f === 'feet') { const n = sampleToFrame(s.frameRate, s.sampleRate, smp); return `${Math.floor(n / 16)}+${pad(n % 16)}`; }
  const ms = Math.round((Math.abs(smp) / s.sampleRate) * 1000); return `${smp < 0 ? '-' : ''}${Math.floor(ms / 60000)}:${pad((ms / 1000) % 60)}.${pad(ms % 1000, 3)}`;
}
/** Nothing can be placed later than this many hours in */ export const MAX_HOURS = 24;
/** Why a typed position can't be used, or null if it can */
export const timeProblem = (s: Session, t: number | null): string | null => (t == null || !Number.isFinite(t) ? 'That isn’t a position in this format' : t < 0 ? 'That is before the start of the session' : t > MAX_HOURS * 3600 * s.sampleRate ? `That is ${Math.round(t / s.sampleRate / 3600).toLocaleString('en-GB')} hours in. Sessions stop at ${MAX_HOURS} hours` : null);
export function parseTime(s: Session, text: string, f: TimeFormat): number | null {
  const x = text.trim(); if (!x) return null;
  if (f === 'samples') { const n = Number(x.replace(/[,\s]/g, '')); return Number.isFinite(n) ? Math.round(n) : null; }
  if (f === 'bars') { const p = x.split(/[|.\s]+/).map(Number); if (p.some(n => !Number.isFinite(n))) return null; return tickToSample(s, bbtToTick(s, (p[0] || 1) - 1, (p[1] || 1) - 1, p[2] || 0)); }
  if (f === 'tc') { const n = tcToFrame(s.frameRate, x); return n == null ? null : frameToSample(s.frameRate, s.sampleRate, n - s.startFrame); }
  if (f === 'feet') { const p = x.split('+').map(Number); if (p.some(n => !Number.isFinite(n))) return null; return frameToSample(s.frameRate, s.sampleRate, p[0] * 16 + (p[1] || 0)); }
  const p = x.split(':').map(Number); if (p.some(n => !Number.isFinite(n))) return null; return Math.round(p.reduce((a, b) => a * 60 + b, 0) * s.sampleRate);
}
export const FRAME_RATES: { label: string; rate: FrameRate }[] = [
  ['23.976', 24000, 1001, false], ['24', 24, 1, false], ['25', 25, 1, false], ['29.97', 30000, 1001, false], ['29.97 drop', 30000, 1001, true], ['30', 30, 1, false], ['30 drop', 30, 1, true], ['50', 50, 1, false], ['59.94', 60000, 1001, false], ['59.94 drop', 60000, 1001, true], ['60', 60, 1, false],
].map(([label, num, den, drop]) => ({ label: label as string, rate: { num, den, drop } as FrameRate }));
