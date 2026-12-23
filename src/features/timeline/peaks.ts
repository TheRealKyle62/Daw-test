import PeakWorker from './peaks.worker?worker';
import { readPCM } from '../../storage/files';
import type { Media } from '../../model/types';
import { repaintTimeline } from './hooks';
export interface Peaks { channels: number; levels: { size: number; n: number; at: number }[]; d: Int16Array }
const got = new Map<string, Peaks | null>(); let w: Worker | null = null; const meta = new Map<string, Media>();
/** null while loading */
export function peaksOf(m: Media): Peaks | null { const p = got.get(m.id); if (p !== undefined) return p; got.set(m.id, null); meta.set(m.id, m); if (!w) { w = new PeakWorker(); w.onmessage = e => { const { id, data } = e.data, x = meta.get(id)!; meta.delete(id); if (!data) return; const levels: Peaks['levels'] = []; let at = 0; for (const size of [128, 1024, 8192]) { const n = Math.ceil(x.length / size); levels.push({ size, n, at }); at += n * x.channels * 2; } got.set(id, { channels: x.channels, levels, d: new Int16Array(data) }); repaintTimeline(); }; } w.postMessage({ id: m.id, file: m.file, channels: m.channels, length: m.length }); return null; }
/** min and max of a media span into out[0], out[1] */
export function span(p: Peaks, ch: number, a: number, b: number, zoom: number, out: Float32Array) { const l = zoom >= 8192 ? p.levels[2] : zoom >= 1024 ? p.levels[1] : p.levels[0]; let i = Math.floor(a / l.size); const e = Math.min(l.n, Math.max(i + 1, Math.ceil(b / l.size))); let lo = 32767, hi = -32768; if (i < 0) i = 0; for (let q = l.at + (ch * l.n + i) * 2; i < e; i++, q += 2) { if (p.d[q] < lo) lo = p.d[q]; if (p.d[q + 1] > hi) hi = p.d[q + 1]; } if (hi < lo) lo = hi = 0; out[0] = lo / 16384; out[1] = hi / 16384; }
const CH = 32768, raw = new Map<string, Float32Array[] | null>();
/** raw samples for close zoom, in blocks of 32768. null while loading */
export function rawBlock(m: Media, i: number): Float32Array[] | null { const k = `${m.id}/${i}`, r = raw.get(k); if (r !== undefined) return r; if (raw.size > 256) for (const x of [...raw.keys()].slice(0, 96)) raw.delete(x); raw.set(k, null); void readPCM(m.file, m.channels, i * CH, CH).then(d => { raw.set(k, d); repaintTimeline(); }); return null; }
export const RAW = CH;
