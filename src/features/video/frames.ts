// Pure helpers: which picture belongs at which sample. No browser APIs, tested in Node.
import { clipsOf, type Clip, type Media, type Session, type Track } from '../../model/types';
/** what the worker learns from a file: presentation times in seconds (sorted), and which frames can start a decode */
export interface FrameIndex { ts: Float64Array; key: Uint8Array; /** container time of media sample 0 */ t0: number; duration: number; width: number; height: number; codec: string }
/** last frame whose time is at or before `sec` (a little slack covers rounding to whole samples) */
export function frameAt(ts: Float64Array, sec: number, slack = 1.5e-5): number { let a = 0, b = ts.length; const x = sec + slack; while (a < b) { const m = (a + b) >> 1; if (ts[m] <= x) a = m + 1; else b = m; } return Math.max(0, a - 1); }
/** frame whose time is nearest, for matching decoder output back to the index */
export function nearest(ts: Float64Array, sec: number) { const i = frameAt(ts, sec, 0); return i + 1 < ts.length && ts[i + 1] - sec < sec - ts[i] ? i + 1 : i; }
export const keyBefore = (key: Uint8Array, f: number) => { while (f > 0 && !key[f]) f--; return f; };
export const speedOf = (m?: Media) => Number(m?.meta?.speed ?? 1) || 1;
/** seconds into the file for a timeline position inside a clip */
export const clipSec = (c: Clip, m: Media, sr: number, pos: number) => { const len = c.loopLen && c.loopLen < c.length ? c.loopLen : 0, r = pos - c.start; return ((c.offset + (len ? r % len : r)) * speedOf(m)) / sr; };
/** timeline sample at which a frame first shows */
export const frameStart = (c: Clip, m: Media, sr: number, ts: Float64Array, f: number) => c.start - c.offset + Math.round((ts[f] * sr) / speedOf(m));
export interface Hit { track: Track; clip: Clip; media: Media }
export function videoTracks(s: Session) { const v = s.tracks.filter(t => t.type === 'video' && !t.inactive), solo = v.filter(t => t.solo); return (solo.length ? solo : v.filter(t => !t.mute)); }
/** the picture on top at a position. Higher tracks win; later clips win within a track. */
export function hitAt(s: Session, pos: number, tracks = videoTracks(s)): Hit | null { for (const t of tracks) { const cs = clipsOf(t); for (let i = cs.length - 1; i >= 0; i--) { const c = cs[i]; if (c.kind === 'video' && !c.mute && c.mediaId && pos >= c.start && pos < c.start + c.length && s.media[c.mediaId]) return { track: t, clip: c, media: s.media[c.mediaId] }; } } return null; }
/** next position after `pos` where the visible clip could change */
export function nextEdge(s: Session, pos: number, tracks = videoTracks(s)): number { let n = Infinity; for (const t of tracks) for (const c of clipsOf(t)) { if (c.kind !== 'video') continue; const e = c.start + c.length; if (c.start > pos && c.start < n) n = c.start; if (e > pos && e < n) n = e; if (c.loopLen && c.loopLen < c.length && pos >= c.start && pos < e) { const w = c.start + (Math.floor((pos - c.start) / c.loopLen) + 1) * c.loopLen; if (w < n) n = w; } } return n; }
const STD = [24000 / 1001, 24, 25, 30000 / 1001, 30, 48, 50, 60000 / 1001, 60, 100, 120];
/** measured rate, snapped to a standard one when it's within rounding, and whether frame lengths vary */
export function measureRate(ts: Float64Array): { fps: number; vfr: boolean } { const n = ts.length; if (n < 2) return { fps: 25, vfr: false }; const d: number[] = []; for (let i = 1; i < n; i++) d.push(ts[i] - ts[i - 1]); const s = [...d].sort((a, b) => a - b), med = s[s.length >> 1], out = d.filter(x => Math.abs(x - med) > Math.max(0.0015, med * 0.05)).length, vfr = out > Math.max(1, n * 0.005); const avg = vfr ? (n - 1) / (ts[n - 1] - ts[0]) : (n - 1 - out) / d.filter(x => Math.abs(x - med) <= Math.max(0.0015, med * 0.05)).reduce((a, b) => a + b, 0); const snap = STD.find(x => Math.abs(x / avg - 1) < 0.0004); return { fps: snap ?? avg, vfr }; }
/** Containers round frame times (WebM to a whole millisecond), which would put a frame a hair after its true start. For steady video, use the exact times instead. */
export function exactTimes(ts: Float64Array): Float64Array { const { fps, vfr } = measureRate(ts); if (vfr || !STD.includes(fps)) return ts; const o = ts.map((_, i) => i / fps); for (let i = 0; i < ts.length; i++) if (Math.abs(o[i] - ts[i]) > 0.0011) return ts; return o; }
export const rateName = (f: number) => String(Math.round(f * 1000) / 1000);
/** consecutive pieces of picture covering start..end, for export. `hit` null = black */
export function segments(s: Session, start: number, end: number): { from: number; to: number; hit: Hit | null }[] { const o: { from: number; to: number; hit: Hit | null }[] = []; let p = start; while (p < end) { const hit = hitAt(s, p), e = Math.min(end, nextEdge(s, p)), l = o[o.length - 1]; if (l && l.hit?.clip.id === hit?.clip.id && !hit?.clip.loopLen) l.to = e; else o.push({ from: p, to: e, hit }); p = e; } return o; }
