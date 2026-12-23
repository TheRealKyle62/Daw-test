// Keeps effects that need audio data (impulse responses, references) loaded, and tempo-synced effects on tempo.
import IrWorker from './ir.worker?worker';
import { onEngine, playhead, setFxData } from '../../audio/engine';
import { fxDef } from '../../fx/registry';
import { editSilent, getSession, onSession, toast } from '../../model/store';
import { bpmAt, sampleToTick } from '../../model/time';
import type { Insert, Media } from '../../model/types';
import { readPCM } from '../../storage/files';
import { TEMPO } from './defs';
let w: Worker | null = null, n = 0; const wait = new Map<number, [(v: any) => void, (e: Error) => void]>();
export function work<T>(fn: string, ...args: unknown[]): Promise<T> { if (!w) { w = new IrWorker(); w.onmessage = e => { const p = wait.get(e.data.id); wait.delete(e.data.id); if (e.data.error) p?.[1](new Error(e.data.error)); else p?.[0](e.data.out); }; } return new Promise((res, rej) => { wait.set(++n, [res, rej]); w!.postMessage({ id: n, fn, args }); }); }
export interface IrExt { ir?: string; irName?: string; decay?: number; stretch?: number; reverse?: boolean }
export const readMedia = (m: Media, max = Infinity) => readPCM(m.file, m.channels, 0, Math.min(m.length, max));
export async function loadIr(x: IrExt, sr = getSession().sampleRate): Promise<Float32Array[]> { const id = x.ir ?? 'factory:hall'; let c: Float32Array[]; if (id.startsWith('factory:')) c = await work('synthIr', id.slice(8), sr); else { const m = getSession().media[id]; if (!m) throw new Error('The impulse response is missing from this session'); c = await readMedia(m, sr * 12); } return work('shapeIr', c, { decay: x.decay ?? 1, stretch: x.stretch ?? 1, reverse: !!x.reverse }, sr); }
const il = (c: Float32Array[]) => { const k = c.length, o = new Float32Array(c[0].length * k); c.forEach((x, j) => { for (let i = 0; i < x.length; i++) o[i * k + j] = x[i]; }); return o; };
const done = new Map<string, string>(); export const irCache = new Map<string, Float32Array[]>(); const irL = new Set<() => void>(); export const onIr = (f: () => void) => (irL.add(f), () => void irL.delete(f));
export const pendingIr = new Set<Promise<unknown>>();
async function load(x: Insert, sr: number) { try { if (x.fx === 'convolution') { const c = await loadIr(x.ext ?? {}, sr); irCache.set(x.id, c); setFxData(x.id, 0, il(c), c.length); } else { const m = getSession().media[(x.ext as any)?.media]; if (m) { const c = await readMedia(m, sr * 240); setFxData(x.id, 0, il(c), c.length); } } } catch (e) { toast((e as Error).message, 'error'); } irL.forEach(f => f()); }
let last: unknown = null; let busy = false;
export function sync() { const s = getSession(); if (busy) return; const bpm = Math.round(bpmAt(s, Math.max(0, sampleToTick(s, playhead()))) * 1000) / 1000; let fix = false;
  for (const t of s.tracks) for (const x of t.inserts) { if (!x) continue; if (x.fx === 'convolution' || (x.fx === 'reference' && (x.ext as any)?.media)) { const k = `${s.id}|${s.sampleRate}|${JSON.stringify(x.ext ?? null)}`; if (done.get(x.id) !== k) { done.set(x.id, k); const p = load(x, s.sampleRate); pendingIr.add(p); void p.finally(() => pendingIr.delete(p)); } } const i = tempoIndex(x.fx); if (i >= 0 && x.params[i] !== bpm) fix = true; }
  if (fix) { busy = true; editSilent(d => { for (const t of d.tracks) for (const x of t.inserts) { if (!x) continue; const def = fxDef(x.fx), i = tempoIndex(x.fx); if (def && i >= 0) { while (x.params.length < i) x.params.push(def.params[x.params.length].def); x.params[i] = bpm; } } }); busy = false; } }
const ti = new Map<string, number>(); const tempoIndex = (fx: string) => { let i = ti.get(fx); if (i == null) ti.set(fx, (i = fxDef(fx)?.params.findIndex(p => p.name === TEMPO) ?? -1)); return i; };
onSession(() => { const s = getSession(); if (s !== last) { last = s; sync(); } }); onEngine('transport', sync);
