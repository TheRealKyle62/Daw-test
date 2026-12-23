// Turns a track's clips into audio. Used by the streaming worker, bounce, freeze and consolidate.
import type { Clip, FadeShape } from '../model/types';
import { activeFx, fxReader } from './clipfx';
/** Fill dst[at..at+n) with channel `ch` of a media file from `offset`. Out-of-range samples must be left untouched (0). */
export type ReadMedia = (mediaId: string, ch: number, offset: number, n: number, dst: Float32Array, at: number) => void;
export function fadeGain(shape: FadeShape, x: number) { x = x < 0 ? 0 : x > 1 ? 1 : x; switch (shape) { case 'linear': return x; case 's': return x * x * (3 - 2 * x); case 'exp': return x * x; case 'log': return Math.sqrt(x); default: return Math.sin((x * Math.PI) / 2); } }
const db = (d: number) => (d <= -144 ? 0 : Math.pow(10, d / 20)); const EDGE = 48; // samples of automatic edge fade, avoids clicks at cuts
export function gainLineAt(l: { t: number; db: number }[], t: number) { if (t <= l[0].t) return l[0].db; for (let i = 1; i < l.length; i++) if (t < l[i].t) { const a = l[i - 1], b = l[i]; return a.db + ((b.db - a.db) * (t - a.t)) / (b.t - a.t || 1); } return l[l.length - 1].db; }
let tA = new Float32Array(0), tB = new Float32Array(0);
/** Adds the clips between pos and pos+n into L and R. `channelsOf` gives a media file's channel count. */
export function renderClips(clips: readonly Clip[], pos: number, n: number, L: Float32Array, R: Float32Array, raw: ReadMedia, channelsOf: (id: string) => number, edgeFades = true) {
  if (tA.length < n) { tA = new Float32Array(n); tB = new Float32Array(n); }
  for (const c of clips) {
    if (c.kind !== 'audio' || !c.mediaId || c.mute) continue; const s = Math.max(pos, c.start), e = Math.min(pos + n, c.start + c.length); if (e <= s) continue;
    const ch = channelsOf(c.mediaId); if (!ch) continue; const fx = c.ext?.fx ? activeFx(c) : null, read = fx ? fxReader(fx, ch, raw) : raw; const len = e - s, at = s - pos, rel = s - c.start; tA.fill(0, 0, len); if (ch > 1) tB.fill(0, 0, len);
    let done = 0; const lp = c.loopLen && c.loopLen > 0 && c.loopLen < c.length ? c.loopLen : 0;
    while (done < len) { const r = rel + done, o = lp ? r % lp : r, m = lp ? Math.min(len - done, lp - o) : len - done; read(c.mediaId, 0, c.offset + o, m, tA, done); if (ch > 1) read(c.mediaId, 1, c.offset + o, m, tB, done); done += m; }
    const b = ch > 1 ? tB : tA, g = db(c.gain), fi = Math.max(c.fadeIn.len, 0), fo = Math.max(c.fadeOut.len, 0), line = c.gainLine && c.gainLine.length ? c.gainLine : null; const E = edgeFades && !c.ext?.noEdge ? Math.min(EDGE, c.length >> 1) : 0;
    const plain = !line && rel >= Math.max(fi, E) && rel + len <= c.length - Math.max(fo, E);
    if (plain) for (let i = 0; i < len; i++) { L[at + i] += tA[i] * g; R[at + i] += b[i] * g; }
    else for (let i = 0; i < len; i++) { const x = rel + i; let k = g; if (fi && x < fi) k *= fadeGain(c.fadeIn.shape, x / fi); else if (x < E && !fi) k *= (x + 1) / E; const y = c.length - 1 - x; if (fo && y < fo) k *= fadeGain(c.fadeOut.shape, y / fo); else if (y < E && !fo) k *= (y + 1) / E; if (line) k *= db(gainLineAt(line, x)); L[at + i] += tA[i] * k; R[at + i] += b[i] * k; }
  }
}
/** play-order sample k -> timeline position */
export function posAt(k: number, start: number, ls: number, le: number) { if (le <= ls || start >= le) return start + k; const first = le - start; return k < first ? start + k : ls + ((k - first) % (le - ls)); }
/** samples left before the loop jumps */
export function untilWrap(pos: number, start: number, ls: number, le: number) { return le <= ls || start >= le ? Infinity : le - pos; }
