// Main-thread side of the audio engine: context, transport, playhead, meters, offline rendering.
import workletUrl from './worklet?worker&url';
import StreamWorker from './stream.worker?worker';
import RenderWorker from './render.worker?worker';
import { compileGraph, isAudible, laneTarget, FeedbackError } from './graph';
import { C, CTRL_BYTES, REC_CH, REC_RING, STATE_BYTES, type FromStream, type FromWorklet, type ToStream, type ToWorklet } from './shared';
import { posAt } from './clips';
import { getSession, getUI, onSession, onUI, setUI, toast } from '../model/store';
import { clipsOf, type Clip, type Session, type Track } from '../model/types';
import { bbtToTick, sampleToTick, tickToBBT, tickToSample } from '../model/time';
import type { RenderJob } from './render.worker';
let ctx: AudioContext | null = null, node: AudioWorkletNode | null = null, stream: Worker | null = null, mod: WebAssembly.Module | null = null; let ctrl!: Int32Array, f64!: Float64Array, mtr!: Float32Array;
let starting: Promise<void> | null = null, gen = 0; const prepared = new Map<number, () => void>(); const listeners = new Map<string, Set<(v: any) => void>>(); const fxData = new Map<string, { id: string; slot: number; pcm: Float32Array; ch: number }>();
/** Events: 'transport' (playing changed or located), 'viz' ({gr, viz, inputs}), 'stopped' ({position}) */
export function onEngine(ev: 'transport' | 'viz' | 'stopped', f: (v: any) => void) { (listeners.get(ev) ?? listeners.set(ev, new Set()).get(ev)!).add(f); return () => void listeners.get(ev)!.delete(f); }
const emit = (ev: string, v?: any) => listeners.get(ev)?.forEach(f => f(v)); const toW = (m: ToWorklet, tr: Transferable[] = []) => node?.port.postMessage(m, tr), toS = (m: ToStream) => stream?.postMessage(m);
export const engineModule = async () => (mod ??= await WebAssembly.compile(await (await fetch(`${import.meta.env.BASE_URL}engine.wasm`)).arrayBuffer()));
let position = 0, playing = false, startAt = 0, slots = new Map<string, number>(), latencySamples = 0;
/** Starts audio. Must first be called from a click or key press. Safe to call repeatedly. */
export function startAudio(): Promise<void> { if (ctx && ctx.sampleRate !== getSession().sampleRate) { shutdown(); } return (starting ??= boot().catch(e => { starting = null; toast(`Audio couldn't start: ${e.message}`, 'error'); throw e; })).then(() => { if (ctx!.state !== 'running') return ctx!.resume(); }); }
export function shutdown() { stop(); void ctx?.close(); ctx = null; node = null; stream?.terminate(); stream = null; starting = null; }
async function boot() {
  if (!globalThis.crossOriginIsolated) throw new Error('this page needs cross-origin isolation headers (see vercel.json)'); const m = await engineModule(); const c = new AudioContext({ sampleRate: getSession().sampleRate, latencyHint: getUI().latencyHint ?? 'interactive' }); ctx = c;
  const cb = new SharedArrayBuffer(CTRL_BYTES), sb = new SharedArrayBuffer(STATE_BYTES), rb = new SharedArrayBuffer(REC_RING * REC_CH * 4); ctrl = new Int32Array(cb); f64 = new Float64Array(sb, 0, 8); mtr = new Float32Array(sb, 64); f64[0] = position;
  stream = new StreamWorker(); stream.onmessage = (e: MessageEvent<FromStream>) => { const d = e.data; if (d.t === 'rings') toW({ t: 'rings', rings: d.rings }); else if (d.t === 'prepared') { prepared.get(d.gen)?.(); prepared.delete(d.gen); } else if (d.t === 'error') { console.error(d.msg); toast(d.msg, 'error'); } emit('stream', d); streamL.forEach(f => f(d)); }; toS({ t: 'init', ctrl: cb, rec: rb });
  await c.audioWorklet.addModule(workletUrl); const n = new AudioWorkletNode(c, 'daw', { numberOfInputs: 1, numberOfOutputs: 1, outputChannelCount: [2], channelCount: REC_CH, channelCountMode: 'max', channelInterpretation: 'discrete' } as any); node = n; await new Promise<void>(res => { n.port.onmessage = (e: MessageEvent<FromWorklet>) => { const d = e.data; if (d.t === 'ready') res(); else if (d.t === 'viz') { if (d.bad) toast('An effect produced invalid audio and was reset', 'error'); emit('viz', d); } else if (d.t === 'error') { console.error(d.msg); toast(`Audio engine: ${d.msg}`, 'error'); } else if (d.t === 'latency') latencySamples = d.samples; }; toW({ t: 'init', mod: m, ctrl: cb, state: sb, rec: rb }); });
  n.connect(c.destination); for (const d of fxData.values()) toW({ t: 'fxdata', ...d }); lastTracks = ''; sync(true); syncClick();
}
const streamL = new Set<(d: FromStream) => void>(); export const onStream = (f: (d: FromStream) => void) => (streamL.add(f), () => void streamL.delete(f)); export const postStream = (m: ToStream) => toS(m);
export const audioContext = () => ctx; export const workletNode = () => node;
/** what each audio track streams */
export function streamTracks(s: Session): { id: string; clips: Clip[] }[] { return s.tracks.filter(t => isAudible(t) && (t.type === 'audio' || (t.type === 'instrument' && t.frozen))).map(t => ({ id: t.id, clips: t.frozen ? frozenClips(t, s) : clipsOf(t) })); }
const fz = new WeakMap<object, Clip[]>(); const frozenClips = (t: Track, s: Session): Clip[] => { let c = fz.get(t.frozen!); if (!c) fz.set(t.frozen!, (c = [{ id: 'frozen', kind: 'audio', name: 'Frozen', mediaId: t.frozen!.mediaId, start: t.frozen!.start, offset: 0, length: s.media[t.frozen!.mediaId]?.length ?? 0, gain: 0, fadeIn: { len: 0, shape: 'power' }, fadeOut: { len: 0, shape: 'power' } }])); return c; };
export const mediaTable = (s: Session) => Object.fromEntries(Object.values(s.media).filter(m => m.kind === 'audio').map(m => [m.id, { file: m.file, channels: m.channels, length: m.length }]));
let lastTracks = '', lastClips: unknown[] = [], lastSess: Session | null = null, lastMon: unknown = null, pend = false;
function sync(force = false) { if (!node) return; const s = getSession(), mon = getUI().monitor; if (!force && s === lastSess && mon === lastMon) return; const st = streamTracks(s), clips: unknown[] = [s.media, ...st.flatMap(t => [t.id, t.clips])];
  if (force || clips.length !== lastClips.length || clips.some((c, i) => c !== lastClips[i])) { toS({ t: 'tracks', tracks: st, media: mediaTable(s) }); lastClips = clips; }
  try { const g = compileGraph(s, mon); toW({ t: 'graph', g }); } catch (e) { toast(e instanceof FeedbackError ? 'That routing would create a feedback loop' : (e as Error).message, 'error'); } if (s.tempo !== lastSess?.tempo || s.meter !== lastSess?.meter) syncClick(); lastSess = s; lastMon = mon; slots.clear(); }
const queue = () => { if (!pend) { pend = true; queueMicrotask(() => { pend = false; sync(); }); } }; onSession(queue); let lc = getUI().click; onUI(() => { if (getUI().monitor !== lastMon) queue(); if (getUI().click !== lc) { lc = getUI().click; syncClick(); } });
/** beat positions as [sample, isDownbeat] pairs */
export function beatTable(s: Session, end: number) { const o: number[] = []; let b = tickToBBT(s, Math.max(0, sampleToTick(s, 0))), bar = b.bar; for (; o.length < 40000; bar++) { const { num } = tickToBBT(s, bbtToTick(s, bar)); for (let i = 0; i < num; i++) { const t = tickToSample(s, bbtToTick(s, bar, i)); if (t > end) return Float64Array.from(o); o.push(t, i ? 0 : 1); } } return Float64Array.from(o); }
export function syncClick() { const s = getSession(); toW({ t: 'click', on: getUI().click, beats: withNegative(s, beatTable(s, 4 * 3600 * s.sampleRate)), gain: getUI().clickGain ?? 0.4 }); }
function withNegative(s: Session, b: Float64Array) { const p = tickToSample(s, bbtToTick(s, 0, 1)), n = tickToBBT(s, 0).num, neg: number[] = []; for (let i = n * 4; i > 0; i--) neg.push(-i * p, i % n ? 0 : 1); const o = new Float64Array(neg.length + b.length); o.set(neg); o.set(b, neg.length); return o; }
/** Immediate parameter change without touching the session, for smooth drags. Follow with edit() to store it. key: see laneTarget() */
export function liveParam(t: Track, key: string, v: number) { const target = laneTarget(t, key); if (target >= 0) toW({ t: 'param', id: t.id, target, v }); }
export function liveNote(trackId: string, on: boolean, pitch: number, vel = 0.8) { void startAudio().then(() => toW({ t: 'note', id: trackId, type: on ? 1 : 0, a: pitch, b: on ? vel : 0 })); }
export function liveEvent(trackId: string, type: number, a: number, b: number) { toW({ t: 'note', id: trackId, type, a, b }); }
/** Interleaved sample data for an insert (impulse response, sampler zone). Also used by offline renders. */
export function setFxData(insertId: string, slot: number, pcm: Float32Array, ch: number) { fxData.set(`${insertId}/${slot}`, { id: insertId, slot, pcm, ch }); toW({ t: 'fxdata', id: insertId, slot, pcm, ch }); }
const watching = new Map<string, number>(); /** ask for an insert's viz() data; arrives in 'viz' events */ export function watchFx(id: string) { watching.set(id, (watching.get(id) ?? 0) + 1); toW({ t: 'watch', ids: [...watching.keys()] }); return () => { const n = watching.get(id)! - 1; if (n) watching.set(id, n); else watching.delete(id); toW({ t: 'watch', ids: [...watching.keys()] }); }; }
export const isPlaying = () => playing;
/** Sample position being heard right now, corrected for output latency. Use for playhead and video. */
export function playhead(): number { if (!playing || !ctx) return position; const s = getSession(), ts = ctx.currentTime; let k = Atomics.load(ctrl, C.readK) - latencySamples + (ts - f64[1]) * s.sampleRate - outputLatency() * s.sampleRate; if (k < 0) k = 0; const p = posAt(k, startAt, cur.ls, cur.le); return p; }
export const outputLatency = () => (ctx ? (ctx.outputLatency || ctx.baseLatency || 0) : 0);
let cur = { start: 0, ls: 0, le: 0 };
export interface PlayOpts { from?: number; loop?: [number, number] | null; record?: boolean; punch?: [number, number]; countInSamples?: number; stopAt?: number }
let stopAt = Infinity;
export async function play(o: PlayOpts = {}) { await startAudio(); if (playing) halt(); const u = getUI(); sync(); await new Promise(r => setTimeout(r, 0)); const from = Math.max(0, Math.round(o.from ?? position)); const lp = o.loop === undefined ? (u.loop && u.selEnd - u.selStart > 64 ? [u.selStart, u.selEnd] : null) : o.loop; cur = { start: lp && (from >= lp[1]) ? lp[0] : from, ls: lp?.[0] ?? 0, le: lp?.[1] ?? 0 }; startAt = cur.start; stopAt = o.stopAt ?? Infinity; const g = ++gen; const ok = new Promise<void>(r => prepared.set(g, r)); toS({ t: 'prepare', gen: g, loop: cur }); await ok; if (g !== gen) return; Atomics.store(ctrl, C.readK, 0); f64[1] = ctx!.currentTime + 1e3; toW({ t: 'play', gen: g, loop: cur, rec: !!o.record, punch: o.punch, countIn: o.countInSamples ?? 0 }); position = cur.start; const t0 = performance.now(); while (ctrl[C.gen] !== g && performance.now() - t0 < 2000) await new Promise(r => setTimeout(r, 2)); playing = true; emit('transport'); if (stopAt !== Infinity) watchStop(g); }
function watchStop(g: number) { const f = () => { if (g !== gen || !playing) return; if (playhead() >= stopAt) stop(); else setTimeout(f, 15); }; f(); }
function halt() { const p = playhead(); toW({ t: 'stop' }); toS({ t: 'halt' }); playing = false; return p; }
/** Returns where playback had reached. The insertion point moves there only if "insertion follows playback" is on. */
export function stop(): number { if (!playing) return position; const at = Math.round(halt()); gen++; position = getUI().insertionFollows ? at : startAt; if (f64) f64[0] = position; if (getUI().insertionFollows) setUI({ selStart: at, selEnd: at }); emit('transport'); emit('stopped', { position: at }); return at; }
export function locate(p: number) { p = Math.max(0, Math.round(p)); if (playing) { void play({ from: p }); return; } position = p; startAt = p; if (f64) f64[0] = p; emit('transport'); }
export const toggle = () => (playing ? (stop(), Promise.resolve()) : play());
/** [peakL, peakR, rmsL, rmsR] linear, or null before audio starts */
export function meterOf(trackId: string, out: Float32Array = new Float32Array(4)): Float32Array | null { if (!mtr) return null; const i = slotFor(trackId); if (i < 0) return null; for (let k = 0; k < 4; k++) out[k] = mtr[i * 4 + k]; return out; }
// The worklet hands out slots lowest-first as strips appear; mirrored here so no round trip is needed.
const mirror = new Map<string, number>(), freeS = Array.from({ length: 320 }, (_, i) => 319 - i); let mirrorSess: Session | null = null, mirrorNode: unknown = null;
function slotFor(id: string) { const s = getSession(); if (mirrorNode !== node) { mirror.clear(); freeS.length = 0; for (let i = 319; i >= 0; i--) freeS.push(i); mirrorNode = node; mirrorSess = null; } if (s !== mirrorSess && !pend) { const ids = s.tracks.filter(isAudible).filter(t => t.type !== 'midi').map(t => t.id), set = new Set(ids); for (const [k, v] of mirror) if (!set.has(k)) { mirror.delete(k); freeS.push(v); } for (const k of ids) if (!mirror.has(k)) mirror.set(k, freeS.pop()!); mirrorSess = s; } return mirror.get(id) ?? -1; }
export const stats = () => ({ load: ctrl ? ctrl[C.load] / 100 : 0, underruns: ctrl ? Atomics.load(ctrl, C.underruns) : 0, latencySamples, outputLatencyMs: outputLatency() * 1000, baseLatencyMs: (ctx?.baseLatency ?? 0) * 1000, state: ctx?.state ?? 'off', sampleRate: ctx?.sampleRate ?? 0, recK: ctrl ? Atomics.load(ctrl, C.recK) : 0 });
let rid = 0; export interface RenderOpts { start: number; end: number; taps?: string[]; files?: string[]; session?: Session; onProgress?: (p: number) => void; signal?: AbortSignal }
/** Offline render through the full mixer, delay-compensated. Returns [L, R] per tap, or nothing when `files` is given. Taps: 'main', 'strip:TRACKID' (post-fader), 'bus:INDEX' (index in compileGraph().buses). */
export async function renderOffline(o: RenderOpts): Promise<Float32Array[][]> { const s = o.session ?? getSession(), w = new RenderWorker(), id = ++rid; const job: RenderJob = { id, mod: await engineModule(), sr: s.sampleRate, graph: compileGraph(s), tracks: streamTracks(s), media: mediaTable(s), start: Math.round(o.start), end: Math.round(o.end), taps: o.taps ?? [], files: o.files, fxData: [...fxData.values()] }; return new Promise((res, rej) => { o.signal?.addEventListener('abort', () => { w.terminate(); rej(new Error('Cancelled')); }); w.onerror = e => { w.terminate(); rej(new Error(e.message)); }; w.onmessage = e => { const d = e.data; if (d.progress != null) o.onProgress?.(d.progress); else { w.terminate(); if (d.error) rej(new Error(d.error)); else res(d.out ?? []); } }; w.postMessage(job); }); }
/** Close the streaming worker's handle so a file can be rewritten or deleted */
export function releaseFile(file: string) { if (!stream) return Promise.resolve(); return new Promise<void>(r => { const off = onStream(d => { if (d.t === 'closed' && d.file === file) { off(); r(); } }); toS({ t: 'closeFile', file }); }); }
