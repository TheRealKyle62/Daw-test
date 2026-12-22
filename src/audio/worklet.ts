/// <reference types="@types/audioworklet" />
import { EngineHost } from './host';
import { posAt, untilWrap } from './clips';
import { C, REC_CH, REC_RING, RMASK, type FromWorklet, type LoopSpec, type ToWorklet } from './shared';
class Daw extends AudioWorkletProcessor {
  host: EngineHost | null = null; ctrl!: Int32Array; f64!: Float64Array; mtr!: Float32Array; rec!: Float32Array; rings: Record<string, { l: Float32Array; r: Float32Array; idx: number }> = {};
  playing = false; k = 0; loop: LoopSpec = { start: 0, ls: 0, le: 0 }; recOn = false; recK = 0; punch: [number, number] | null = null; pre = 0; idle = 0;
  click = false; beats: Float64Array = new Float64Array(0); cg = 0.5; cp = 0; cph = 0; cenv = 0; cf = 1000; watch: string[] = []; n = 0; /* 1 ms clock: accurate only as an average over a second */ busy = 0; span = 0; inPk = new Float32Array(REC_CH); inputs: Float32Array[] = []; seg = 0; fade: Record<string, number> = {};
  constructor() { super(); this.port.onmessage = e => { try { this.on(e.data); } catch (x) { this.send({ t: 'error', msg: String((x as Error).message) }); } }; }
  send(m: FromWorklet) { this.port.postMessage(m); }
  on(m: ToWorklet) { switch (m.t) {
    case 'init': this.ctrl = new Int32Array(m.ctrl); this.f64 = new Float64Array(m.state, 0, 8); this.mtr = new Float32Array(m.state, 64); this.rec = new Float32Array(m.rec); this.host = new EngineHost(m.mod, sampleRate); this.send({ t: 'ready' }); break;
    case 'graph': this.host!.setGraph(m.g); this.f64[2] = this.host!.latency; this.send({ t: 'latency', samples: this.host!.latency }); break;
    case 'rings': this.rings = {}; for (const id in m.rings) { const s = m.rings[id].sab; this.rings[id] = { l: new Float32Array(s, 0, RMASK + 1), r: new Float32Array(s, (RMASK + 1) * 4), idx: m.rings[id].idx }; } break;
    case 'param': this.host!.setParam(m.id, m.target, m.v); break;
    case 'play': this.host!.reset(); this.k = 0; this.loop = m.loop; this.recOn = m.rec; this.recK = 0; this.punch = m.punch ?? null; this.pre = m.countIn; this.playing = true; this.seekClick(m.loop.start - m.countIn); this.ctrl[C.gen] = m.gen; Atomics.store(this.ctrl, C.readK, 0); Atomics.store(this.ctrl, C.recK, 0); Atomics.store(this.ctrl, C.recording, m.rec ? 1 : 0); Atomics.store(this.ctrl, C.playing, 1); break;
    case 'stop': this.playing = false; this.recOn = false; Atomics.store(this.ctrl, C.recording, 0); Atomics.store(this.ctrl, C.playing, 0); this.host?.allNotesOff(); break;
    case 'click': this.click = m.on; this.beats = m.beats; this.cg = m.gain; this.seekClick(this.f64?.[0] ?? 0); break;
    case 'note': this.host?.noteEvent(m.id, m.type, m.a, m.b); break; case 'fxdata': this.host?.setFxData(m.id, m.slot, m.pcm, m.ch); break; case 'watch': this.watch = m.ids; break; case 'reset': this.host?.reset(); } }
  seekClick(p: number) { let i = 0; while (i * 2 < this.beats.length && this.beats[i * 2] < p) i++; this.cp = i; }
  doClick(pos: number, n: number, L: Float32Array, R: Float32Array, at: number, on: boolean) { for (let i = 0; i < n; i++) { while (this.cp * 2 < this.beats.length && this.beats[this.cp * 2] <= pos + i) { if (on && this.beats[this.cp * 2] === pos + i) { this.cenv = 1; this.cph = 0; this.cf = this.beats[this.cp * 2 + 1] ? 1760 : 1175; } this.cp++; } if (this.cenv > 1e-4) { const v = Math.sin(this.cph * 6.283185) * this.cenv * this.cg; this.cph += this.cf / sampleRate; this.cenv *= Math.exp(-1 / (0.012 * sampleRate)); L[at + i] += v; R[at + i] += v; } } }
  fill = (g: { id: string; monitor?: number[] }, _s: number, L: Float32Array, R: Float32Array, n: number) => {
    const r = this.rings[g.id]; if (this.playing && this.pre <= 0 && r) { const w = Atomics.load(this.ctrl, C.writeK + r.idx); if (w >= this.k + n) { for (let i = 0; i < n; i++) { const j = (this.k + i) & RMASK; L[i] = r.l[j]; R[i] = r.r[j]; } if (this.fade[g.id]) { for (let i = 0; i < n; i++) { L[i] *= i / n; R[i] *= i / n; } this.fade[g.id] = 0; } } else { Atomics.add(this.ctrl, C.underruns, 1); this.fade[g.id] = 1; } }
    if (g.monitor) { const a = this.inputs[g.monitor[0]], b = this.inputs[g.monitor[1] ?? g.monitor[0]]; if (a) for (let i = 0; i < n; i++) { L[i] += a[this.seg + i]; R[i] += (b ?? a)[this.seg + i]; } } };
  process(ins: Float32Array[][], outs: Float32Array[][]): boolean {
    const L = outs[0][0], R = outs[0][1] ?? new Float32Array(L.length), N = L.length, h = this.host; if (!h) return true; const inp = (this.inputs = ins[0] ?? []); const t0 = Date.now();
    for (let c = 0; c < inp.length && c < REC_CH; c++) { let p = this.inPk[c] * 0.98; const x = inp[c]; for (let i = 0; i < N; i++) { const a = Math.abs(x[i]); if (a > p) p = a; } this.inPk[c] = p; }
    let at = 0; while (at < N) { this.seg = at; let n = Math.min(N - at, 128);
      if (!this.playing) { const o = h.process(this.f64[0], n, false, this.fill); L.set(o[0].subarray(0, n), at); R.set(o[1].subarray(0, n), at); if (this.cenv > 1e-4) this.doClick(-1e12, n, L, R, at, false); at += n; continue; }
      if (this.pre > 0) { n = Math.min(n, this.pre); const p = this.loop.start - this.pre; const o = h.process(p, n, false, this.fill); L.set(o[0].subarray(0, n), at); R.set(o[1].subarray(0, n), at); this.doClick(p, n, L, R, at, true); this.pre -= n; this.f64[0] = p; at += n; if (this.pre <= 0) this.seekClick(this.loop.start); continue; }
      const { start, ls, le } = this.loop, pos = posAt(this.k, start, ls, le); n = Math.min(n, untilWrap(pos, start, ls, le));
      const o = h.process(pos, n, true, this.fill); L.set(o[0].subarray(0, n), at); R.set(o[1].subarray(0, n), at); if (this.click || this.cenv > 1e-4) this.doClick(pos, n, L, R, at, this.click);
      if (this.recOn) { const m = REC_RING - 1; for (let c = 0; c < REC_CH; c++) { const x = inp[c] ?? null, base = c * REC_RING; for (let i = 0; i < n; i++) this.rec[base + ((this.recK + i) & m)] = x ? x[at + i] : 0; } this.recK += n; Atomics.store(this.ctrl, C.recK, this.recK); }
      this.k += n; at += n; Atomics.store(this.ctrl, C.readK, this.k); this.f64[0] = posAt(this.k, start, ls, le); if (le > ls && start < le && pos + n >= le) this.seekClick(ls); }
    this.f64[1] = currentTime + N / sampleRate; this.mtr.set(h.meters); this.busy += Date.now() - t0; this.span += (N / sampleRate) * 1000; if (this.span > 1000) { this.ctrl[C.load] = Math.round((this.busy / this.span) * 10000); this.busy = this.span = 0; } Atomics.add(this.ctrl, C.blockSeq, 1);
    if (++this.n % 12 === 0) { const gr: Record<string, number> = {}, viz: Record<string, Float32Array> = {}; for (const [id, f] of h.fx) { const g = h.ex.fx_gr(f.h); if (g) gr[id] = g; } for (const id of this.watch) { const f = h.fx.get(id); if (!f) continue; const p = h.ex.fx_viz(f.h), l = h.ex.fx_viz_len(); if (p && l) viz[id] = new Float32Array(h.ex.memory.buffer, p, l).slice(); } const b = h.ex.bad_fx(); let bad: string | undefined; if (b > 0) for (const [id, f] of h.fx) if (f.h === b) bad = id; this.send({ t: 'viz', gr, viz, inputs: Array.from(this.inPk.subarray(0, inp.length)), bad }); }
    return true; }
}
registerProcessor('daw', Daw);
