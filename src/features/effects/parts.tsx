import { useEffect, useRef, useState } from 'react';
import { onEngine, watchFx } from '../../audio/engine';
import { fxDef } from '../../fx/registry';
import { edit, getSession, trackOf } from '../../model/store';
import type { Insert, Track } from '../../model/types';
import { ParamControl, showMenu } from '../../ui/controls';
import { modOf, move, release, setParam, shown, touch } from '../automation';
import { paramMenu } from '../mixer/widgets';
import { TEMPO } from './defs';
import './effects.css';
export interface VP { track: Track; insert: Insert }
export const idx = (fx: string, name: string) => fxDef(fx)!.params.findIndex(p => p.name === name);
export const key = (i: Insert, n: number) => `fx.${i.id}.${n}`;
export const val = (v: VP, n: number) => shown(v.track, key(v.insert, n)) ?? fxDef(v.insert.fx)!.params[n].def;
/** One parameter by index or name, wired to automation, undo and groups */
export function P({ v, n, label }: { v: VP; n: number | string; label?: string }) { const i = typeof n === 'number' ? n : idx(v.insert.fx, n), d = fxDef(v.insert.fx)!.params[i], k = key(v.insert, i), t = v.track; return <div onContextMenu={e => { e.preventDefault(); e.stopPropagation(); showMenu(e.clientX, e.clientY, paramMenu(t.id, k)); }}><ParamControl def={d} mod={modOf(t, k)} label={label} value={shown(t, k)} onStart={() => touch(t.id, k)} onLive={x => move(t.id, k, x)} onChange={x => setParam(t.id, k, x)} onEnd={() => release(t.id, k)} /></div>; }
export const Ps = ({ v, names }: { v: VP; names: (string | number)[] }) => <div className="grp">{names.map(n => <P key={n} v={v} n={n} />)}</div>;
/** All settings, minus the tempo that follows the session and anything the sync switch makes irrelevant */
export function TempoGrid(v: VP) { const d = fxDef(v.insert.fx)!, sy = d.params.findIndex(p => /sync$/i.test(p.name)), on = sy >= 0 && val(v, sy) > 0.5; return <div className="fxv"><div className="grp" style={{ paddingTop: 2 }}>{d.params.map((p, n) => p.name === TEMPO || (sy >= 0 && (on ? /^(LFO )?rate$|^time/i.test(p.name) : /note/i.test(p.name))) ? null : <P key={n} v={v} n={n} />)}</div></div>; }
/** Latest meter data from the engine, in a ref so drawing doesn't re-render */
export function useViz(id: string, f?: (x: Float32Array) => void) { const r = useRef<Float32Array | null>(null), g = useRef(f); g.current = f; useEffect(() => { const a = watchFx(id), b = onEngine('viz', d => { const x = d.viz[id]; if (x) { r.current = x; g.current?.(x); } }); return () => { a(); b(); }; }, [id]); return r; }
export const setExt = (v: VP, label: string, x: Record<string, unknown>) => edit(label, s => { const i = trackOf(s, v.track.id)?.inserts.find(q => q?.id === v.insert.id); if (i) i.ext = { ...i.ext, ...x }; }, `ext${v.insert.id}${Object.keys(x)}`);
export const F0 = 20, F1 = 20000; export const fx = (f: number, w: number) => (Math.log(f / F0) / Math.log(F1 / F0)) * w, xf = (x: number, w: number) => F0 * (F1 / F0) ** Math.min(1, Math.max(0, x / w));
export function freqGrid(g: CanvasRenderingContext2D, w: number, h: number, c: (n: string) => string) { g.font = `500 11px ${c('--font')}`; g.fillStyle = c('--faint'); g.strokeStyle = c('--grid'); g.lineWidth = 1; g.beginPath(); for (const d of [10, 100, 1000, 10000]) for (let k = 1; k < 10; k++) { const f = d * k; if (f <= F0 || f >= F1) continue; const x = Math.round(fx(f, w)) + 0.5; g.moveTo(x, 0); g.lineTo(x, h); } g.stroke(); for (const [f, t] of [[50, '50'], [100, '100'], [200, '200'], [500, '500'], [1000, '1k'], [2000, '2k'], [5000, '5k'], [10000, '10k']] as const) g.fillText(t, fx(f, w) + 3, h - 4); }
export function useNow(ms = 150) { const [, s] = useState(0); useEffect(() => { const i = setInterval(() => s(x => x + 1), ms); return () => clearInterval(i); }, [ms]); }
export const live = (v: VP): VP => { const t = trackOf(getSession(), v.track.id) ?? v.track; return { track: t, insert: t.inserts.find(x => x?.id === v.insert.id) ?? v.insert }; };
