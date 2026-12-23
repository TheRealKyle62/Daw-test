import offlineUrl from '../../wasm/offline.wasm?url';
// Runs Dsp methods in a small pool of workers.
import W from './dsp.worker?worker';
import type { Dsp } from './dsp';
type M = { [K in keyof Dsp]: Dsp[K] extends (...a: any[]) => any ? K : never }[keyof Dsp];
interface Job { fn: string; args: unknown[]; sr: number; res: (v: any) => void; rej: (e: Error) => void } interface Wk { w: Worker; job: Job | null }
let mod: Promise<WebAssembly.Module> | null = null, n = 0; const pool: Wk[] = [], queue: Job[] = []; const max = Math.max(1, Math.min(4, (navigator.hardwareConcurrency || 4) - 1));
const load = () => (mod ??= fetch(offlineUrl).then(async r => { if (!r.ok) throw new Error("The processing module didn't load"); return WebAssembly.compile(await r.arrayBuffer()); }).catch(e => { mod = null; throw e; }));
async function next() { const m = await load(); if (!queue.length) return; let k = pool.find(p => !p.job); if (!k) { if (pool.length >= max) return; const w = new W(), me: Wk = { w, job: null }; k = me; pool.push(me); w.onmessage = e => { const j = me.job!; me.job = null; if (e.data.error) j.rej(new Error(e.data.error)); else j.res(e.data.out); void next(); }; w.onerror = e => { me.job?.rej(new Error(e.message || 'Processing failed')); pool.splice(pool.indexOf(me), 1); w.terminate(); void next(); }; } const j = queue.shift()!; k.job = j; try { k.w.postMessage({ id: ++n, mod: m, sr: j.sr, fn: j.fn, args: j.args }); } catch (e) { k.job = null; j.rej(e as Error); void next(); } }
export function dsp<K extends M>(sr: number, fn: K, ...args: Parameters<Dsp[K]>): Promise<ReturnType<Dsp[K]>> { return new Promise((res, rej) => { const j = { fn, args, sr, res, rej }; queue.push(j); next().catch(e => { const i = queue.indexOf(j); if (i >= 0) queue.splice(i, 1); rej(e); }); }); }
