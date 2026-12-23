// Drives one WebAssembly engine. Runs in the audio worklet, the bounce worker and Node tests, so no DOM here.
import { compileScript, type ScriptInst } from './scriptfx';
import { SRC, T, reads, writes, type GFx, type GraphSpec, type GStrip } from './graph';
export const BLOCK = 128;
function sameEvents(a: Float64Array, b?: Float64Array) { if (!b || a.length !== b.length) return false; for (let i = 0; i < a.length; i++) if (a[i] !== b[i]) return false; return true; }
/** true when every note sounding at `pos` in the old events is still held in the new ones, so an edit elsewhere needn't cut it */
export function stillHeld(a: Float64Array, b: Float64Array, pos: number) { const at = (e: Float64Array) => { const m = new Map<number, number[]>(); for (let i = 0; i < e.length && e[i] < pos; i += 4) { const ty = e[i + 1], p = e[i + 2]; if (ty === 1) (m.get(p) ?? m.set(p, []).get(p)!).push(e[i]); else if (ty === 0) m.get(p)?.shift(); } return m; }; const n = at(b); for (const [p, o] of at(a)) { const h = n.get(p) ?? []; if (o.length !== h.length || o.some((t, i) => t !== h[i])) return false; } return true; }
/** fills L and R (n samples) for a streaming strip */
export type FillInput = (g: GStrip, slot: number, L: Float32Array, R: Float32Array, n: number) => void;
interface FxInst { h: number; type: number; params: number[]; ext: string; js?: number }
interface JsUnit { script?: ScriptInst; bridge?: number; params: number[] }
const BRIDGE_LATENCY = 128;
export class EngineHost {
  ex: any; private slots = new Map<string, number>(); private free: number[] = []; private prev = new Map<string, GStrip>(); fx = new Map<string, FxInst>(); graph: GraphSpec = { strips: [], order: [], buses: [] };
  /** arrival latency per strip, and total to the main output */ latency = 0; stripLatency = new Map<string, number>(); busArrival: number[] = []; /** per strip: latency of its own effects, delay added to line it up, engine slot */ stripDelays: Record<string, [number, number, number]> = {}; private outArrival: number[] = []; private evPos = new Map<string, number>(); private lastEnd = -1; private playPos = -1; /** varispeed: notes don't fire */ skipEvents = false; private buf: ArrayBuffer | null = null; private inV: [Float32Array, Float32Array][] = []; private oV!: [Float32Array, Float32Array]; private mV!: Float32Array;
  /** sample data for effects, by key; see setFxData */ private data = new Map<string, { slot: number; pcm: Float32Array; ch: number }[]>();
  /** scripts and plugin bridges, by the id the engine gave them */ private js = new Map<number, JsUnit>(); /** set by the worklet: moves audio to and from a bridged plugin */ onBridge: ((slot: number, L: Float32Array, R: Float32Array, n: number) => void) | null = null; onBridgeParam: ((slot: number, i: number, v: number) => void) | null = null; onScriptError: ((insertId: string, msg: string) => void) | null = null;
  constructor(mod: WebAssembly.Module, public sr: number) { const f32 = (p: number, n: number) => new Float32Array(this.ex.memory.buffer, p, n);
    const env = { js_fx: (id: number, l: number, r: number, kl: number, kr: number, n: number) => { const u = this.js.get(id); if (!u) return; if (u.bridge != null) this.onBridge?.(u.bridge, f32(l, n), f32(r, n), n); else u.script?.process(f32(l, n), f32(r, n), kl ? f32(kl, n) : null, kr ? f32(kr, n) : null, n); },
      js_fx_param: (id: number, i: number, v: number) => { const u = this.js.get(id); if (!u) return; u.params[i] = v; if (u.bridge != null) this.onBridgeParam?.(u.bridge, i, v); else u.script?.param(i, v); } };
    this.ex = new WebAssembly.Instance(mod, { env }).exports; this.ex.init(sr); for (let i = 319; i >= 0; i--) this.free.push(i); }
  private views() { const b = this.ex.memory.buffer; if (b !== this.buf) { this.buf = b; this.inV = []; for (let i = 0; i < 320; i++) this.inV.push([new Float32Array(b, this.ex.in_l(i), BLOCK), new Float32Array(b, this.ex.in_r(i), BLOCK)]); this.oV = [new Float32Array(b, this.ex.out_l(), BLOCK), new Float32Array(b, this.ex.out_r(), BLOCK)]; this.mV = new Float32Array(b, this.ex.meters(), 320 * 4); } }
  get meters() { this.views(); return this.mV; } slotOf(id: string) { return this.slots.get(id) ?? -1; }
  private ensureFx(f: GFx) { const ek = JSON.stringify(f.ext ?? null); let i = this.fx.get(f.id); if (i && i.type !== f.type) { this.ex.fx_free(i.h); i = undefined; } if (!i) { i = { h: this.ex.fx_new(f.type), type: f.type, params: [], ext: ek }; this.fx.set(f.id, i); this.data.get(f.id)?.forEach(d => this.sendData(i!.h, d)); if (f.type === 5 || f.type === 6) this.setupJs(f, i); } else if (i.ext !== ek && (f.type === 5 || f.type === 6)) { i.ext = ek; this.setupJs(f, i); } f.params.forEach((v, k) => { if (i!.params[k] !== v) { this.ex.fx_param(i!.h, k, v); i!.params[k] = v; } }); return i.h; }
  private setupJs(f: GFx, i: FxInst) { const p = this.ex.fx_viz(i.h); i.js = Math.round(new Float32Array(this.ex.memory.buffer, p, 1)[0]); const u: JsUnit = { params: this.js.get(i.js)?.params ?? [] }; this.js.set(i.js, u); let lat = 0;
    if (f.type === 6) { u.bridge = Number(f.ext?.slot ?? -1); lat = u.bridge >= 0 ? BRIDGE_LATENCY + Number(f.ext?.latency ?? 0) : 0; } else { u.script = compileScript(String(f.ext?.code ?? ''), this.sr, m => this.onScriptError?.(f.id, m)); u.params.forEach((v, k) => u.script!.param(k, v)); lat = u.script.latency; }
    this.ex.fx_param(i.h, 99, lat); }
  private sendData(h: number, d: { slot: number; pcm: Float32Array; ch: number }) { if (!h) return; const p = this.ex.xmalloc(d.pcm.length * 4); new Float32Array(this.ex.memory.buffer, p, d.pcm.length).set(d.pcm); this.ex.fx_data(h, d.slot, p, d.pcm.length / d.ch, d.ch); this.ex.xmfree(p); }
  /** Give an insert sample data (impulse response, sampler zone). Interleaved. Kept and re-sent if the effect is rebuilt. */
  setFxData(insertId: string, slot: number, pcm: Float32Array, ch: number) { const a = (this.data.get(insertId) ?? []).filter(d => d.slot !== slot); a.push({ slot, pcm, ch }); this.data.set(insertId, a); const i = this.fx.get(insertId); if (i) this.sendData(i.h, { slot, pcm, ch }); }
  setGraph(g: GraphSpec) {
    const { ex } = this; const ids = new Set(g.strips.map(s => s.id)), used = new Set<string>();
    for (const [id, sl] of this.slots) if (!ids.has(id)) { ex.strip_free(sl); this.slots.delete(id); this.prev.delete(id); this.free.push(sl); }
    for (const s of g.strips) { if (!this.slots.has(s.id)) this.slots.set(s.id, this.free.pop()!); for (const f of s.fx) if (f) { used.add(f.id); this.ensureFx(f); } }
    for (const [id, f] of this.fx) if (!used.has(id)) { if (f.js) this.js.delete(f.js); ex.fx_free(f.h); this.fx.delete(id); }
    // Delay compensation: every signal reaching a bus is held back to match the latest one.
    const by = new Map(g.strips.map(s => [s.id, s])), busLat = new Array(g.buses.length).fill(0), pre = new Map<string, number>(), post = new Map<string, number>();
    for (const id of g.order) { const s = by.get(id)!; if (s.src === SRC.vca) { pre.set(id, 0); post.set(id, 0); continue; } let a = s.src === SRC.bus || s.src === SRC.master ? busLat[s.idx] : 0; for (const b of reads(s)) a = Math.max(a, busLat[b]); let l = 0; for (const f of s.fx) if (f) l += ex.fx_latency(this.fx.get(f.id)!.h); pre.set(id, a); post.set(id, a + l); for (const b of writes(s)) busLat[b] = Math.max(busLat[b], a + l); if (s.src === SRC.master) busLat[s.idx] = a + l; }
    // busLat now holds final arrival times (writers are always ordered before readers); masters add on top, so writers align to the pre-master time
    const wLat = new Array(g.buses.length).fill(0); for (const s of g.strips) for (const b of writes(s)) wLat[b] = Math.max(wLat[b], post.get(s.id)!);
    this.busArrival = busLat; this.outArrival = wLat; this.latency = busLat[0]; this.stripDelays = Object.fromEntries(g.strips.map(s => [s.id, [post.get(s.id)! - pre.get(s.id)!, s.out >= 0 && s.src !== SRC.master && s.src !== SRC.vca ? wLat[s.out] - post.get(s.id)! : 0, this.slots.get(s.id)!]])); this.stripLatency = post;
    for (const s of g.strips) { const sl = this.slots.get(s.id)!, p = this.prev.get(s.id), srcLat = s.src === SRC.bus || s.src === SRC.master ? (s.src === SRC.master ? pre.get(s.id)! : busLat[s.idx]) : 0;
      ex.strip_set(sl, s.src, s.src === SRC.stream ? 0 : s.idx, s.src === SRC.master ? -1 : s.out, s.vca ? this.slots.get(s.vca) ?? -1 : -1, +s.mono, post.get(s.id), Math.max(0, pre.get(s.id)! - srcLat), s.out >= 0 && s.src !== SRC.master ? wLat[s.out] - post.get(s.id)! : 0);
      for (let i = 0; i < 10; i++) { const f = s.fx[i]; ex.strip_fx(sl, i, f ? this.fx.get(f.id)!.h : 0, f ? +f.bypass : 0, f ? f.sc : -1); const d = s.sends[i]; ex.strip_send(sl, i, d ? d.bus : -1, d ? +d.pre : 0, d ? wLat[d.bus] - post.get(s.id)! : 0); if (d) { ex.strip_param(sl, T.send + i, d.level); ex.strip_param(sl, T.sendMute + i, +d.mute); ex.strip_param(sl, T.sendPan + i, d.pan); } }
      for (const k in s.params) if (!p || p.params[k] !== s.params[k]) ex.strip_param(sl, +k, s.params[k]);
      ex.lanes_clear(sl); for (const l of s.lanes) { const q = ex.xmalloc(l.data.length * 8); new Float64Array(ex.memory.buffer, q, l.data.length).set(l.data); ex.lane_add(sl, l.target, q, l.data.length / 3); ex.xmfree(q); }
      if (p?.events && !sameEvents(p.events, s.events) && !(s.events && this.playPos >= 0 && stillHeld(p.events, s.events, this.playPos))) this.noteEvent(s.id, 4, 0, 0); this.prev.set(s.id, s); if (s.events !== p?.events) this.evPos.delete(s.id); }
    const q = ex.xmalloc(g.order.length * 4 + 4); new Int32Array(ex.memory.buffer, q, g.order.length).set(g.order.map(i => this.slots.get(i)!)); ex.order_set(q, g.order.length); ex.xmfree(q); this.graph = g; this.lastEnd = -1;
  }
  /** After process(), a strip's post-fader signal and how late it is. Used for stems and track bounce. */
  tapStrip(id: string): { L: Float32Array; R: Float32Array; latency: number } | null { const sl = this.slots.get(id), g = this.prev.get(id); if (sl == null || !g) return null; this.views(); return { L: this.inV[sl][0], R: this.inV[sl][1], latency: g.out >= 0 && g.src !== SRC.master ? this.outArrival[g.out] : this.stripLatency.get(id) ?? 0 }; }
  tapBus(i: number) { const b = this.ex.memory.buffer; return { L: new Float64Array(b, this.ex.bus_l(i), BLOCK), R: new Float64Array(b, this.ex.bus_r(i), BLOCK), latency: this.busArrival[i] ?? 0 }; }
  setParam(stripId: string, target: number, v: number) { const s = this.slots.get(stripId); if (s == null) return; this.ex.strip_param(s, target, v); const g = this.prev.get(stripId); if (g && target < 10) g.params[target] = v; if (target >= T.fx && g) { const f = g.fx[Math.floor((target - T.fx) / 100)]; const i = f && this.fx.get(f.id); if (i) i.params[(target - T.fx) % 100] = v; } }
  /** live note to the first instrument on a strip. type: 0 off 1 on 2 cc 3 bend 4 all off */
  noteEvent(stripId: string, type: number, a: number, b: number, off = 0) { for (const f of this.prev.get(stripId)?.fx ?? []) if (f && f.type >= 100 && f.type < 150) { this.ex.fx_event(this.fx.get(f.id)!.h, type, a, b, off); return; } }
  allNotesOff() { for (const s of this.graph.strips) if (s.events) this.noteEvent(s.id, 4, 0, 0); }
  reset() { this.ex.reset_all(); for (const u of this.js.values()) u.script?.reset(); this.lastEnd = this.playPos = -1; }
  /** Renders up to 128 samples. Result is in the returned views until the next call. */
  process(pos: number, n: number, playing: boolean, fill: FillInput): [Float32Array, Float32Array] {
    this.views();
    if (playing && !this.skipEvents) { const jump = pos !== this.lastEnd; for (const s of this.graph.strips) { const e = s.events; if (!e) continue; let i = this.evPos.get(s.id) ?? -1; if (jump || i < 0) { if (jump && this.lastEnd >= 0) this.noteEvent(s.id, 4, 0, 0); let a = 0, b = e.length / 4; while (a < b) { const m = (a + b) >> 1; if (e[m * 4] < pos) a = m + 1; else b = m; } i = a; } for (; i * 4 < e.length && e[i * 4] < pos + n; i++) this.noteEvent(s.id, e[i * 4 + 1], e[i * 4 + 2], e[i * 4 + 3], e[i * 4] - pos); this.evPos.set(s.id, i); } this.lastEnd = this.playPos = pos + n; }
    for (const s of this.graph.strips) if (s.src === SRC.stream || s.monitor) { const sl = this.slots.get(s.id)!, [L, R] = this.inV[sl]; L.fill(0); R.fill(0); fill(s, sl, L, R, n); }
    this.ex.process(pos, n, +playing); this.views(); return this.oV;
  }
}
