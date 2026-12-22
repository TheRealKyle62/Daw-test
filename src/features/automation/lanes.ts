// Automation maths. No browser APIs, so it is tested in Node.
import { fxDef } from '../../fx/registry';
import type { AutoPoint, Track } from '../../model/types';
export interface Spec { name: string; min: number; max: number; def: number; unit?: string; discrete: boolean; options?: string[] }
/** Range and name of an automatable parameter, or null if it no longer exists */
export function paramSpec(t: Track, key: string): Spec | null {
  const p = key.split('.'); if (key === 'vol') return { name: 'Volume', min: -144, max: 12, def: 0, unit: 'dB', discrete: false }; if (key === 'trim') return { name: 'Trim', min: -36, max: 36, def: 0, unit: 'dB', discrete: false }; if (key === 'pan') return { name: t.channels === 2 ? 'Pan left' : 'Pan', min: -1, max: 1, def: t.channels === 2 ? -1 : 0, discrete: false }; if (key === 'panR') return { name: 'Pan right', min: -1, max: 1, def: 1, discrete: false }; if (key === 'mute') return { name: 'Mute', min: 0, max: 1, def: 0, discrete: true, options: ['Off', 'On'] };
  if (p[0] === 'send') { const L = String.fromCharCode(65 + +p[1]); return p[2] === 'mute' ? { name: `Send ${L} mute`, min: 0, max: 1, def: 0, discrete: true, options: ['Off', 'On'] } : p[2] === 'pan' ? { name: `Send ${L} pan`, min: -1, max: 1, def: 0, discrete: false } : { name: `Send ${L} level`, min: -144, max: 12, def: 0, unit: 'dB', discrete: false }; }
  if (p[0] === 'fx') { const i = t.inserts.find(x => x?.id === p[1]), d = i && fxDef(i.fx), q = d?.params[+p[2]]; return q ? { name: `${d.name}: ${q.name}`, min: q.min, max: q.max, def: q.def, unit: q.unit, discrete: !!q.options, options: q.options } : null; } return null;
}
/** The stored (non-automated) value */
export function baseValue(t: Track, key: string): number { const p = key.split('.'); if (key === 'vol') return t.volume; if (key === 'mute') return +t.mute; if (key === 'pan' || key === 'panR' || key === 'trim') return t[key]; if (p[0] === 'send') { const s = t.sends[+p[1]]; return !s ? 0 : p[2] === 'mute' ? +s.mute : p[2] === 'pan' ? s.pan : s.level; } const i = t.inserts.find(x => x?.id === p[1]); return i?.params[+p[2]] ?? (i && fxDef(i.fx)?.params[+p[2]]?.def) ?? 0; }
export function setBase(t: Track, key: string, v: number) { const p = key.split('.'); if (key === 'vol') t.volume = v; else if (key === 'mute') t.mute = v > 0.5; else if (key === 'pan' || key === 'panR' || key === 'trim') t[key] = v; else if (p[0] === 'send') { const s = t.sends[+p[1]]; if (s) { if (p[2] === 'mute') s.mute = v > 0.5; else if (p[2] === 'pan') s.pan = v; else s.level = v; } } else { const i = t.inserts.find(x => x?.id === p[1]), d = i && fxDef(i.fx); if (i && d) { for (let k = i.params.length; k < d.params.length; k++) i.params[k] = d.params[k].def; i.params[+p[2]] = v; } } }
/** Same interpolation as the engine */
export function laneAt(p: AutoPoint[], t: number): number { const n = p.length; if (t < p[0].t) return p[0].v; if (t >= p[n - 1].t) return p[n - 1].v; let a = 0, b = n - 1; while (b - a > 1) { const m = (a + b) >> 1; if (p[m].t <= t) a = m; else b = m; } const A = p[a], B = p[b]; if (A.c === 'hold') return A.v; let x = B.t > A.t ? (t - A.t) / (B.t - A.t) : 1; if (A.c === 's') x = x * x * (3 - 2 * x); else if (A.c === 'exp') x = x * x; return A.v + (B.v - A.v) * x; }
export const hasLane = (t: Track, key: string) => t.autoMode !== 'off' && !!t.auto[key]?.points.length && !t.auto[key].suspended;
/** Value in force at a position: the lane if it is active, otherwise the stored value */
export const valueAt = (t: Track, key: string, pos: number) => (hasLane(t, key) ? laneAt(t.auto[key].points, pos) : baseValue(t, key));
/** Drops points that sit within `tol` of a straight line between their neighbours */
export function thin(p: AutoPoint[], tol: number, discrete = false): AutoPoint[] { if (p.length < 3) return p; if (discrete) return p.filter((x, i) => !i || x.v !== p[i - 1].v); if (tol <= 0) return p; const keep = new Uint8Array(p.length); keep[0] = keep[p.length - 1] = 1; const st: [number, number][] = [[0, p.length - 1]]; while (st.length) { const [a, b] = st.pop()!; let w = tol, k = -1; for (let i = a + 1; i < b; i++) { const y = p[a].v + ((p[b].v - p[a].v) * (p[i].t - p[a].t)) / (p[b].t - p[a].t || 1), d = Math.abs(p[i].v - y); if (d > w) { w = d; k = i; } } if (k > 0) { keep[k] = 1; st.push([a, k], [k, b]); } } return p.filter((_, i) => keep[i]); }
export const THIN = { off: 0, little: 0.0005, some: 0.002, more: 0.006, most: 0.02 } as const;
export const tolerance = (s: Spec, level: keyof typeof THIN) => THIN[level] * (s.unit === 'dB' && s.min <= -100 ? 48 : s.max - s.min);
/** Replaces [t0, t1] of a lane with recorded points, gliding back to the old automation afterwards */
export function splice(old: AutoPoint[], base: number, t0: number, t1: number, rec: AutoPoint[], glide: number, discrete = false): AutoPoint[] {
  if (!rec.length) return old; t0 = Math.max(0, Math.round(t0)); t1 = Math.max(t0, Math.round(t1)); const at = (t: number) => (old.length ? laneAt(old, t) : base), g = discrete ? 1 : Math.max(1, Math.round(glide)); const c = discrete ? ({ c: 'hold' } as const) : {}; const out = old.filter(p => p.t < t0 - 1);
  if (t0 > 0) out.push({ t: t0 - 1, v: at(t0 - 1), ...c }); let last = -1; for (const p of rec) { const t = Math.min(t1, Math.max(t0, Math.round(p.t))); if (t > last) { out.push({ t, v: p.v, ...c }); last = t; } } const v = rec[rec.length - 1].v; if (last < t1) out.push({ t: t1, v, ...c });
  out.push({ t: t1 + g, v: at(t1 + g), ...c }, ...old.filter(p => p.t > t1 + g)); return out;
}
export const typeOf = (key: string) => (key.startsWith('fx.') ? 'plugin' : key.startsWith('send.') ? (key.endsWith('level') ? 'send level' : key.endsWith('pan') ? 'send pan' : 'send mute') : key === 'panR' ? 'pan' : key === 'vol' ? 'volume' : key);
export const TYPES = ['volume', 'pan', 'mute', 'trim', 'send level', 'send pan', 'send mute', 'plugin'];
export const canTrim = (key: string) => key === 'vol' || key === 'trim' || /^send\.\d+\.level$/.test(key);
