// Session -> flat engine description. Pure function, no browser APIs, tested in Node.
import { CapacityError, overLimit } from '../model/limits';
import { fxDef } from '../fx/registry';
import { tickToSample, sampleToTick } from '../model/time';
import { exprEvents } from '../model/expr';
import { compileMods, type GMod } from './mods';
import { MAIN_BUS, clipsOf, type Session, type Track } from '../model/types';
import { SUR, SUR_KEYS, convert, isWide, lawExp, type Format } from './surround';
export const SRC = { none: 0, stream: 1, bus: 2, master: 3, vca: 4 } as const;
export interface GFx { id: string; type: number; params: number[]; bypass: boolean; sc: number; ext?: Record<string, unknown>; /** bus per drum pad, -1 = with the rest */ pads?: number[] }
export interface GSend { bus: number; pre: boolean; level: number; pan: number; mute: boolean }
export interface GStrip { id: string; src: number; idx: number; out: number; vca: string | null; mono: boolean; params: Record<number, number>; fx: (GFx | null)[]; sends: (GSend | null)[]; lanes: { target: number; data: Float64Array }[]; /** targets a hand is on: leave their value alone */ held?: number[]; mods?: GMod[]; /** [sample, type, a, b] per event, sorted */ events?: Float64Array; monitor?: number[]; /** extra output buses */ xouts?: number[]; /** manual delay in samples */ delay?: number; /** set when the strip plays from or into a bus wider than stereo */ wide?: { inF: Format; outF: Format; /** a mono or stereo source placed by the surround panner */ pan: boolean } }
export interface GraphSpec { strips: GStrip[]; order: string[]; buses: string[]; fmts?: Format[]; /** exponent on the sine law, 1 = -3 dB */ law?: number; /** main output to stereo, [L row, R row] x channels */ fold?: Float32Array; sessionFold?: Session['fold'] }
export const T = { vol: 0, pan: 1, mute: 2, panR: 3, smute: 4, width: 5, trim: 6, send: 10, sendMute: 20, sendPan: 30, sur: 40, fx: 1000 };
const CURVE = { linear: 0, hold: 1, s: 2, exp: 3 } as const;
/** automation keys: vol, pan, panR, mute, trim, send.N.level|mute|pan, fx.INSERTID.PARAM */
export function laneTarget(t: Track, key: string): number { const p = key.split('.'); if (p[0] === 'send') return (p[2] === 'mute' ? T.sendMute : p[2] === 'pan' ? T.sendPan : T.send) + Number(p[1]); if (p[0] === 'sur') { const i = SUR_KEYS.indexOf(p[1] as 'x'); return i < 0 ? -1 : T.sur + i; } if (p[0] === 'fx') { const i = t.inserts.findIndex(x => x?.id === p[1]); return i < 0 ? -1 : T.fx + i * 100 + Number(p[2]); } return (T as any)[key] ?? -1; }
export const isAudible = (t: Track) => !t.inactive && t.type !== 'video' && !(t.type === 'folder' && !t.input);
/** Decides whether a script's code may run. The plugins feature sets it; code that isn't allowed is left out, so the insert passes audio through. */
export const scriptGate = { allowed: (_code: string): boolean => true }; const gateExt = (x: { fx: string; ext?: Record<string, unknown> }) => (x.fx === 'script' && x.ext?.code && !scriptGate.allowed(String(x.ext.code)) ? { ...x.ext, code: '' } : x.ext);
export class FeedbackError extends Error {}
/** The surround position in force. Until it has been moved it follows the pan knob, so routing a track to a surround bus doesn't shift it. */
export const surOf = (t: Track) => ({ ...SUR, ...(t.channels === 1 && { x: t.pan }), ...t.sur });
/** True when the surround panner places this track, rather than left-right pan */ export const pansWide = (s: Session, t: Track) => { const f = (id: string | null) => isWide(s.buses.find(b => b.id === id)?.format); return !['vca', 'master', 'midi', 'video'].includes(t.type) && f(t.output) && !(['aux', 'folder'].includes(t.type) && f(t.input)); }; export const inputWide = (s: Session, t: Track) => ['aux', 'folder', 'master'].includes(t.type) && isWide(s.buses.find(b => b.id === t.input)?.format);
/** Channels a track carries after its fader */ export const stripFormat = (s: Session, t: Track): Format => (inputWide(s, t) ? s.buses.find(b => b.id === t.input)!.format! : pansWide(s, t) ? s.buses.find(b => b.id === t.output)!.format! : 'stereo');
/** Buses the pads of a drum machine play into, by pad number */
export const padBuses = (t: Track): string[] => (t.frozen ? [] : t.inserts.flatMap(i => (i?.fx === 'drums' ? Object.values((i.ext?.padOut ?? {}) as Record<string, string>) : [])));
/** Every bus a track's own signal plays into */ export const outsOf = (t: Track) => [t.output, ...(t.outs ?? []), ...t.sends.map(d => d?.bus)].filter((b): b is string => !!b);
/** ids of tracks that solo should silence */
export function soloMuted(s: Session): Set<string> {
  const out = new Set<string>(), solo = s.tracks.filter(t => t.solo); if (!solo.length) return out; const keep = new Set<string>(solo.map(t => t.id));
  for (const t of solo) if (t.type === 'vca') s.tracks.filter(x => x.vca === t.id).forEach(x => keep.add(x.id)); else if (t.type === 'folder') s.tracks.filter(x => x.parent === t.id).forEach(x => keep.add(x.id));
  // downstream: anything fed by a kept track. upstream: tracks feeding a soloed aux
  for (let ch = true; ch; ) { ch = false; for (const t of s.tracks) { if (!keep.has(t.id)) { if (t.input && s.tracks.some(x => keep.has(x.id) && (outsOf(x).includes(t.input!) || padBuses(x).includes(t.input!)))) { keep.add(t.id); ch = true; } } } }
  const up = new Set(solo.filter(t => t.input && t.type !== 'master').map(t => t.input!)); for (let ch = true; ch; ) { ch = false; for (const t of s.tracks) if ((up.has(t.output!) || t.outs?.some(o => up.has(o))) && !keep.has(t.id)) { keep.add(t.id); ch = true; if (t.input) up.add(t.input); } }
  for (const t of s.tracks) if (!keep.has(t.id) && !t.soloSafe && t.type !== 'master' && t.type !== 'vca') out.add(t.id); return out;
}
export function midiEvents(s: Session, t: Track, tracks: Track[]): Float64Array {
  const ev: number[][] = []; const src = [t, ...tracks.filter(x => x.type === 'midi' && x.output === t.id && !x.mute && !x.inactive)];
  for (const tr of src) for (const c of clipsOf(tr)) { if (c.kind !== 'midi' || c.mute) continue; const end = c.start + c.length, lp = c.loopLen && c.loopLen < c.length ? c.loopLen : 0;
    for (let base = c.start; base < end; base += lp || c.length) { const t0 = sampleToTick(s, base) - (sampleToTick(s, c.start + c.offset) - sampleToTick(s, c.start)), lim = lp ? Math.min(end, base + lp) : end;
      for (const n of c.notes ?? []) { if (n.mute) continue; if (n.prob != null && n.prob < 1 && hash(n.id + base) >= n.prob) continue; const a = tickToSample(s, t0 + n.t), b = Math.min(lim, tickToSample(s, t0 + n.t + n.d)); if (a < base || a >= lim) continue; ev.push([a, 1, n.p, n.v / 127], [Math.max(a + 1, b - 1), 0, n.p, 0]); if (n.expr) ev.push(...exprEvents(n, q => tickToSample(s, t0 + n.t + q), b - 1, s.sampleRate / 100)); }
      for (const x of c.cc ?? []) { const a = tickToSample(s, t0 + x.t); if (a >= base && a < lim) ev.push(x.cc === 128 ? [a, 3, 0, x.v] : [a, 2, x.cc, x.cc === 129 ? x.v : x.v / 127]); } } }
  ev.sort((a, b) => a[0] - b[0] || a[1] - b[1]); return Float64Array.from(ev.flat());
}
function hash(x: string) { let h = 2166136261; for (let i = 0; i < x.length; i++) h = Math.imul(h ^ x.charCodeAt(i), 16777619); return (h >>> 0) / 4294967296; }
/** `held`: "TRACKID/key" lanes a hand is currently on, so the lane doesn't fight the fader */
export function compileGraph(s: Session, monitor: Record<string, boolean> = {}, held?: ReadonlySet<string>): GraphSpec {
  const over = overLimit(s); if (over) throw new CapacityError(over); const buses = [MAIN_BUS, ...s.buses.map(b => b.id).filter(b => b !== MAIN_BUS)]; const bi = (id: string | null | undefined) => (id ? buses.indexOf(id) : -1); const sm = soloMuted(s); const tr = s.tracks.filter(isAudible).filter(t => t.type !== 'midi'); let stream = 0; const fmts = buses.map(b => s.buses.find(x => x.id === b)?.format ?? 'stereo');
  const strips: GStrip[] = tr.map(t => {
    const src = t.type === 'vca' ? SRC.vca : t.type === 'master' ? SRC.master : t.type === 'audio' || (t.frozen && t.type === 'instrument') ? SRC.stream : t.type === 'instrument' ? SRC.none : t.input ? SRC.bus : SRC.none;
    const params: Record<number, number> = { [T.vol]: t.volume, [T.pan]: t.pan, [T.panR]: t.panR, [T.mute]: +t.mute, [T.smute]: +sm.has(t.id), [T.width]: t.width, [T.trim]: t.frozen ? 0 : t.trim };
    const lanes: GStrip['lanes'] = [], hold = held ? Object.keys(t.auto).filter(k => held.has(`${t.id}/${k}`)).map(k => laneTarget(t, k)) : []; if (t.autoMode !== 'off') for (const k in t.auto) { const l = t.auto[k]; if (l.suspended || !l.points.length || held?.has(`${t.id}/${k}`) || (t.frozen && (k === 'trim' || k.startsWith('fx.')))) continue; const target = laneTarget(t, k); if (target < 0) continue; const d = new Float64Array(l.points.length * 3); l.points.forEach((p, i) => { d[i * 3] = p.t; d[i * 3 + 1] = p.v; d[i * 3 + 2] = CURVE[p.c ?? 'linear']; }); lanes.push({ target, data: d }); }
    const fx = t.inserts.map((x): GFx | null => { if (!x || t.frozen) return null; const d = fxDef(x.fx); return d ? { id: x.id, type: d.type, params: d.params.map((p, i) => x.params[i] ?? p.def), bypass: x.bypass, sc: bi(x.sidechain), ext: gateExt(x), ...(x.fx === 'drums' && Object.keys((x.ext?.padOut as object) ?? {}).length && { pads: Array.from({ length: 16 }, (_, i) => bi((x.ext!.padOut as any)[i])) }) } : null; });
    const bus = src === SRC.bus || src === SRC.master, idx = bus ? bi(t.input) : 0, out = bi(t.output), inF = bus ? fmts[idx] ?? 'stereo' : 'stereo', to = src !== SRC.master && out >= 0 ? fmts[out] : 'stereo', wide = src !== SRC.vca && (isWide(inF) || isWide(to)) ? { inF, outF: isWide(inF) ? inF : to, pan: !isWide(inF) } : undefined; if (wide?.pan) { const p = surOf(t); SUR_KEYS.forEach((k, i) => { params[T.sur + i] = p[k]; }); if (t.channels === 1 && !t.auto['sur.x']?.points.length) for (const l of lanes) if (l.target === T.pan) l.target = T.sur; } const xouts = src === SRC.master || src === SRC.vca ? [] : [...new Set(t.outs ?? [])].map(bi).filter(b => b >= 0 && b !== out).slice(0, 6);
    return { id: t.id, src, idx: src === SRC.stream ? stream++ : src === SRC.bus || src === SRC.master ? bi(t.input) : 0, out: bi(t.output), vca: t.vca && tr.some(x => x.id === t.vca) ? t.vca : null, ...(hold.length && { held: hold }), ...(t.ext?.mods ? { mods: compileMods(s, t, k => laneTarget(t, k), bi) } : {}), mono: t.channels === 1 && src !== SRC.master, params, fx, sends: t.sends.map(d => (d && bi(d.bus) >= 0 ? { bus: bi(d.bus), pre: d.pre, level: d.level, pan: d.pan, mute: d.mute } : null)), lanes, events: t.type === 'instrument' && !t.frozen ? midiEvents(s, t, s.tracks) : undefined, monitor: monitor[t.id] ? t.recInput ?? [0] : undefined, ...(xouts.length && { xouts }), ...(t.delay && src !== SRC.master && src !== SRC.vca && { delay: Math.round(t.delay) }), ...(wide && { wide }) };
  });
  return { strips, order: sortStrips(strips), buses, fmts, law: lawExp(s.panLaw), fold: convert(fmts[0], 'stereo', s.fold), sessionFold: s.fold };
}
export const writes = (g: GStrip) => [...(g.src !== SRC.master && g.out >= 0 ? [g.out] : []), ...(g.xouts ?? []), ...g.sends.filter(Boolean).map(x => x!.bus), ...padWrites(g)]; const padWrites = (g: GStrip) => g.fx.flatMap(f => f?.pads?.filter(b => b >= 0) ?? []);
export const reads = (g: GStrip) => [...(g.src === SRC.bus ? [g.idx] : []), ...g.fx.filter(f => f && f.sc >= 0).map(f => f!.sc), ...(g.mods ?? []).filter(m => m.src >= 0).map(m => m.src)];
function sortStrips(st: GStrip[]): string[] {
  const deps = new Map<GStrip, Set<GStrip>>(); const W = new Map<number, GStrip[]>(), M = new Map<number, GStrip[]>(); const byId = new Map(st.map(x => [x.id, x]));
  for (const g of st) { for (const b of writes(g)) (W.get(b) ?? W.set(b, []).get(b)!).push(g); if (g.src === SRC.master) (M.get(g.idx) ?? M.set(g.idx, []).get(g.idx)!).push(g); }
  for (const g of st) { const d = new Set<GStrip>(); if (g.vca) d.add(byId.get(g.vca)!); if (g.src === SRC.master) { W.get(g.idx)?.forEach(x => d.add(x)); const m = M.get(g.idx)!; const i = m.indexOf(g); if (i > 0) d.add(m[i - 1]); } for (const b of reads(g)) { W.get(b)?.forEach(x => d.add(x)); M.get(b)?.forEach(x => d.add(x)); } deps.set(g, d); }
  const out: string[] = [], state = new Map<GStrip, number>(); const visit = (g: GStrip) => { const v = state.get(g); if (v === 2) return; if (v === 1) throw new FeedbackError(`Feedback loop through ${g.id}`); state.set(g, 1); deps.get(g)!.forEach(visit); state.set(g, 2); out.push(g.id); };
  st.forEach(visit); return out;
}
/** null if fine, otherwise the track whose routing closes a loop */
export function findFeedback(s: Session): string | null { try { compileGraph(s); return null; } catch (e) { if (e instanceof FeedbackError) { const id = e.message.split(' ').pop()!; return s.tracks.find(t => t.id === id)?.name ?? id; } throw e; } }
