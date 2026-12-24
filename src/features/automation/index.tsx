import { registerCommand } from '../../model/commands';
import { edit, getSession, getUI, setUI, toast, useSession, useUI } from '../../model/store';
import type { AutoMode } from '../../model/types';
import { playhead } from '../../audio/engine';
import { openPanel, registerPanel, trackMenu } from '../../ui/registry';
import { Modulators } from './Modulators';
export { addMod, canModulate, hasMod, modOf } from './Modulators';
import { applyCapture, autoMatch, capture, captureCount, previewCount, setPreview, targets, writePreview, writeRange } from './recorder';
import { paramSpec, thin, THIN, tolerance, TYPES, typeOf } from './lanes';
export { baseValue, laneAt, paramSpec, valueAt } from './lanes';
export { move, release, setParam, shown, touch, isWriting } from './recorder';
export const MODES: [AutoMode, string][] = [['off', 'Off'], ['read', 'Read'], ['touch', 'Touch'], ['latch', 'Latch'], ['touchlatch', 'Touch/Latch'], ['write', 'Write'], ['trim', 'Trim']];
const sel = () => getUI().selTracks, hasSel = () => sel().length > 0; const forSel = (label: string, f: (t: any) => void) => edit(label, s => { for (const t of s.tracks) if (sel().includes(t.id)) f(t); });
const suspended = (type: string) => { const l = getSession().tracks.flatMap(t => Object.entries(t.auto).filter(([k, x]) => typeOf(k) === type && x.points.length).map(x => x[1])); return l.length > 0 && l.every(x => x.suspended); };
export function suspendType(type: string, on = !suspended(type), ids?: string[]) { edit(`${on ? 'Suspend' : 'Resume'} ${type} automation`, s => { for (const t of s.tracks) if (!ids || ids.includes(t.id)) for (const k in t.auto) if (typeOf(k) === type) t.auto[k].suspended = on; }); }
/** Makes a lane visible in the Edit window, creating it if needed */
export function showLane(id: string, key: string) { edit('Show automation lane', s => { const t = s.tracks.find(x => x.id === id)!; t.auto[key] ??= { points: [] }; t.viewLane = key; if (t.height < 60) t.height = 84; }); }
registerCommand(
  ...MODES.map(([m, l]) => ({ id: `auto.mode.${m}`, title: `Automation mode: ${l}`, menu: 'Options', when: hasSel, checked: () => hasSel() && getSession().tracks.every(t => !sel().includes(t.id) || t.autoMode === m), run: () => forSel(`Automation ${l.toLowerCase()}`, t => { t.autoMode = m; }) })),
  { id: 'auto.toStart', title: 'Write automation to start', menu: 'Event', run: () => writeRange(targets(), 0, Math.round(playhead()), 'Write to start') },
  { id: 'auto.toEnd', title: 'Write automation to end', menu: 'Event', run: () => writeRange(targets(), Math.round(playhead()), Infinity, 'Write to end') },
  { id: 'auto.toAll', title: 'Write automation to whole track', menu: 'Event', run: () => writeRange(targets(), 0, Infinity, 'Write to all') },
  { id: 'auto.toSel', title: 'Write automation to selection', menu: 'Event', keys: ['Mod+Alt+Slash'], run: () => { const u = getUI(); if (u.selEnd <= u.selStart) { toast('Make a selection in the Edit window first'); return; } writeRange(targets(), u.selStart, u.selEnd, 'Write to selection'); } },
  { id: 'auto.match', title: 'Match: release latched automation', menu: 'Event', run: () => { if (!autoMatch()) toast('No latched moves to release'); } },
  { id: 'auto.preview', title: 'Automation preview', menu: 'Event', checked: () => !!getUI().autoPreview, run: () => setPreview(!getUI().autoPreview) },
  { id: 'auto.writePreview', title: 'Write previewed values', menu: 'Event', run: writePreview },
  { id: 'auto.capture', title: 'Capture automation values', menu: 'Event', run: capture },
  { id: 'auto.applyCapture', title: 'Write captured values', menu: 'Event', run: () => { if (!captureCount()) toast('Capture some values first'); else applyCapture(); } },
  { id: 'auto.thin', title: 'Thin automation on selected tracks', menu: 'Event', when: hasSel, run: () => { const lv = (getUI().autoThin ?? 'some') as keyof typeof THIN; let n = 0; forSel('Thin automation', t => { for (const k in t.auto) { const sp = paramSpec(t, k); if (!sp) continue; const p = thin(t.auto[k].points, tolerance(sp, lv === 'off' ? 'some' : lv), sp.discrete); n += t.auto[k].points.length - p.length; t.auto[k].points = p; } }); toast(`Removed ${n} points`); } },
  { id: 'auto.suspendTrack', title: 'Suspend all automation on selected tracks', menu: 'Event', when: hasSel, run: () => { const on = !getSession().tracks.filter(t => sel().includes(t.id)).every(t => Object.values(t.auto).every(l => l.suspended)); forSel(on ? 'Suspend automation' : 'Resume automation', t => { for (const k in t.auto) t.auto[k].suspended = on; }); } },
  { id: 'auto.clear', title: 'Clear all automation on selected tracks', menu: 'Event', when: hasSel, run: () => forSel('Clear automation', t => { t.auto = {}; }) },
);
registerCommand({ id: 'auto.modulators', title: 'Modulators', menu: 'Track', run: () => openPanel('modulators') }); trackMenu.push('auto.suspendTrack', 'auto.clear', 'auto.modulators');
const Cmd = ({ id, children, on, dis }: { id: string; children: string; on?: boolean; dis?: boolean }) => <button className="btn" aria-pressed={on} disabled={dis} onClick={() => void import('../../model/commands').then(c => c.runCommand(id))}>{children}</button>;
function Panel() {
  const u = useUI(x => [x.autoThin ?? 'some', x.autoGlide ?? 200, !!x.autoPreview, x.autoRev, x.selTracks.length] as const); const sus = useSession(() => TYPES.map(suspended).join()).split(','); const modes = useSession(s => s.tracks.filter(t => sel().includes(t.id)).map(t => t.autoMode)); const m = new Set(modes);
  return <div className="col" style={{ padding: 12, gap: 14 }}>
    <section className="col"><b>Mode for {u[4] === 1 ? 'the selected track' : `${u[4]} selected tracks`}</b><div className="row" style={{ flexWrap: 'wrap' }}>{MODES.map(([k, l]) => <Cmd key={k} id={`auto.mode.${k}`} on={m.size === 1 && m.has(k)} dis={!u[4]}>{l}</Cmd>)}</div></section>
    <section className="col"><b>Write current values to</b><div className="row" style={{ flexWrap: 'wrap' }}><Cmd id="auto.toStart">Start</Cmd><Cmd id="auto.toEnd">End</Cmd><Cmd id="auto.toAll">Whole track</Cmd><Cmd id="auto.toSel">Selection</Cmd><Cmd id="auto.match">Match</Cmd></div></section>
    <section className="col"><b>Try before writing</b><div className="row" style={{ flexWrap: 'wrap' }}><Cmd id="auto.preview" on={u[2]}>Preview</Cmd><Cmd id="auto.writePreview" dis={!previewCount()}>{previewCount() ? `Write ${previewCount()} previewed` : 'Write previewed'}</Cmd><Cmd id="auto.capture">Capture</Cmd><Cmd id="auto.applyCapture" dis={!captureCount()}>{captureCount() ? `Write ${captureCount()} captured` : 'Write captured'}</Cmd></div></section>
    <section className="col"><b>Suspend by type</b><div className="row" style={{ flexWrap: 'wrap' }}>{TYPES.map((t, i) => <button key={t} className="btn" aria-pressed={sus[i] === 'true'} onClick={() => suspendType(t)}>{t[0].toUpperCase() + t.slice(1)}</button>)}</div></section>
    <div className="form"><label htmlFor="at">Thinning</label><select id="at" className="field" value={u[0]} onChange={e => setUI({ autoThin: e.target.value })}>{Object.keys(THIN).map(k => <option key={k} value={k}>{k[0].toUpperCase() + k.slice(1)}</option>)}</select><label htmlFor="ag">Glide back over</label><div className="row"><input id="ag" type="number" className="field" min={0} max={5000} step={10} style={{ width: 80 }} value={u[1]} onChange={e => setUI({ autoGlide: Math.max(0, +e.target.value || 0) })} /> ms</div></div></div>;
}
registerPanel({ id: 'automation', title: 'Automation', component: Panel, dock: 'float', keep: true, w: 440 }, { id: 'modulators', title: 'Modulators', component: Modulators, dock: 'right' });
