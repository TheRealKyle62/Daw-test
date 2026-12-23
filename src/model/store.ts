// Single source of truth. Undo works by keeping earlier immutable sessions, so every edit() is undoable for free.
import { produce, setAutoFreeze } from 'immer';
import { useSyncExternalStore } from 'react';
import { makeSession } from './factory'; import { SEL_KEYS, normaliseSelection } from './selection';
import { overLimit } from './limits';
import { clipsOf, type Clip, type ID, type Session, type Track } from './types';
setAutoFreeze(false);
type L = () => void;
/** Not saved and not undoable */
export interface UIState {
  selStart: number; selEnd: number; /** track ids covered by the edit selection */ selTracks: ID[]; selClips: ID[];
  armed: Record<ID, boolean>; monitor: Record<ID, boolean>;
  view: 'edit' | 'mix' | 'both'; /** samples per pixel */ zoom: number; scroll: number;
  editMode: 'slip' | 'grid' | 'relgrid' | 'shuffle' | 'spot'; tool: 'smart' | 'trim' | 'select' | 'grab' | 'pencil' | 'scrub' | 'zoom'; trimMode: 'standard' | 'stretch' | 'loop';
  /** grid and nudge: bars value like '1/16', or 'frame', 'ms:10', 'samples:1', 'bar' */ grid: string; nudge: string;
  mainFormat: 'bars' | 'minsec' | 'tc' | 'samples' | 'feet'; subFormat: 'bars' | 'minsec' | 'tc' | 'samples' | 'feet';
  loop: boolean; preRoll: number; postRoll: number; preRollOn: boolean; postRollOn: boolean; click: boolean; countIn: number; follow: 'none' | 'page' | 'continuous'; insertionFollows: boolean;
  panels: string[]; theme: 'dark' | 'light'; toast: { msg: string; kind: 'info' | 'error'; id: number; act?: { label: string; run: () => void } } | null; dirty: boolean;
  [k: string]: any;
}
export const initialUI: UIState = { selStart: 0, selEnd: 0, selTracks: [], selClips: [], armed: {}, monitor: {}, view: 'edit', zoom: 512, scroll: 0, editMode: 'slip', tool: 'smart', trimMode: 'standard', grid: '1/4', nudge: 'frame', mainFormat: 'bars', subFormat: 'minsec', loop: false, preRoll: 2, postRoll: 2, preRollOn: false, postRollOn: false, click: false, countIn: 0, follow: 'page', insertionFollows: false, panels: [], theme: 'dark', toast: null, dirty: false };
let session: Session = makeSession(); let ui: UIState = { ...initialUI };
interface Hist { label: string; session: Session; key?: string; at: number }
let past: Hist[] = [], future: Hist[] = []; let histVersion = 0;
const sL = new Set<L>(), uL = new Set<L>();
export const getSession = () => session; export const getUI = () => ui;
export const onSession = (f: L) => (sL.add(f), () => void sL.delete(f)); export const onUI = (f: L) => (uL.add(f), () => void uL.delete(f));
export function setUI(p: Partial<UIState> | ((u: UIState) => Partial<UIState>)) { const was = ui; ui = { ...ui, ...(typeof p === 'function' ? p(ui) : p) }; if (SEL_KEYS.some(k => ui[k] !== was[k])) { const x = normaliseSelection(session, ui as any, was as any); if (x) ui = { ...ui, ...x }; } uL.forEach(f => f()); }
/** Called when a session change (an edit, undo, redo) moved the start of the selection with the clips in it */ export const selMoved = new Set<(start: number) => void>();
function changed(p: Partial<UIState>) { const x = normaliseSelection(session, ui as any), at = ui.selStart; if (x || Object.keys(p).some(k => ui[k] !== p[k])) { ui = { ...ui, ...p, ...x }; uL.forEach(f => f()); } if (ui.selStart !== at) selMoved.forEach(f => f(ui.selStart)); sL.forEach(f => f()); }
/** Each returns a reason to refuse an edit, or null */
export const guards: ((next: Session, now: Session) => string | null)[] = [(n, o) => (n.tracks === o.tracks && n.buses === o.buses ? null : overLimit(n) && !overLimit(o) ? overLimit(n) : null)];
/** Change the session. Calls sharing a `key` within 1.2 s merge into one undo step: use it for drags. */
export function edit(label: string, fn: (s: Session) => void, key?: string) {
  const next = produce(session, d => { fn(d as Session); }); if (next === session) return; for (const g of guards) { const no = g(next, session); if (no) { toast(no, 'error'); return; } }
  const last = past[past.length - 1], now = Date.now();
  if (key && last && last.key === key && now - last.at < 1200) last.at = now; else { past.push({ label, session, key, at: now }); if (past.length > 500) past.shift(); }
  future = []; session = next; histVersion++; changed({ dirty: true });
}
/** Change without an undo step: automation writes in progress, waveform cache info, track heights */
export function editSilent(fn: (s: Session) => void) { const n = produce(session, d => { fn(d as Session); }); if (n !== session) { session = n; changed({ dirty: true }); } }
export function undo() { const h = past.pop(); if (!h) return; future.push({ label: h.label, session, at: 0 }); session = h.session; histVersion++; changed({ dirty: true }); }
export function redo() { const h = future.pop(); if (!h) return; past.push({ label: h.label, session, at: 0 }); session = h.session; histVersion++; changed({ dirty: true }); }
export const history = () => ({ past: past.map(h => h.label), future: future.map(h => h.label).reverse(), version: histVersion });
/** negative = undo n steps, positive = redo n steps */
export function jumpHistory(n: number) { while (n < 0) { undo(); n++; } while (n > 0) { redo(); n--; } }
/** How a session looks when it is opened. Real preferences (grid, counters, theme, click sound) are left alone. */
const FRESH: Partial<UIState> = { view: 'edit', zoom: 512, loop: false, click: false, panels: [], preRollOn: false, postRollOn: false, playRange: false, rangeStart: undefined, rangeEnd: undefined, openFx: [], openSends: [], objSel: false, universe: false, playlistView: undefined, playlistSel: undefined, playlistPick: undefined, snapTarget: undefined, listen: undefined, spill: undefined, fxAB: undefined, snapCmp: null, midiClip: undefined, midiSel: [], waveZoom: 1, dropAt: undefined };
export function loadSession(s: Session) { if (s.id !== session.id || ui.home) ui = { ...ui, ...FRESH }; session = s; past = []; future = []; histVersion++; ui = { ...ui, selStart: 0, selEnd: 0, selTracks: [], selClips: [], armed: {}, monitor: {}, scroll: 0, dirty: false }; uL.forEach(f => f()); sL.forEach(f => f()); }
function shallow(a: any, b: any) { if (Object.is(a, b)) return true; if (Array.isArray(a) && Array.isArray(b)) return a.length === b.length && a.every((x, i) => Object.is(x, b[i])); return false; }
function hook<S, T>(sub: (f: L) => () => void, get: () => S) { return (sel: (s: S) => T): T => { let last: { v: T } | null = null; const snap = () => { const v = sel(get()); if (last && shallow(last.v, v)) return last.v; last = { v }; return v; }; return useSyncExternalStore(sub, snap); }; }
/** React: re-renders only when the selected value changes. Arrays compare element by element. */
export const useSession = <T,>(sel: (s: Session) => T): T => hook<Session, T>(onSession, getSession)(sel);
export const useUI = <T,>(sel: (s: UIState) => T): T => hook<UIState, T>(onUI, getUI)(sel);
export const trackOf = (s: Session, id: ID) => s.tracks.find(t => t.id === id);
export { clipsOf } from './types';
export function findClip(s: Session, id: ID): { track: Track; clip: Clip } | null { for (const t of s.tracks) for (const c of clipsOf(t)) if (c.id === id) return { track: t, clip: c }; return null; }
export function toast(msg: string, kind: 'info' | 'error' = 'info', act?: { label: string; run: () => void }) { setUI({ toast: { msg, kind, id: Date.now(), act } }); }
/** Says what an edit did and offers to take it back. Safe to press late: it won't undo something else. */
export function undoToast(msg: string) { const v = histVersion; toast(msg, 'info', { label: 'Undo', run: () => { if (histVersion === v) undo(); else toast('Other changes came after that. Edit, Undo history goes back to any point'); } }); }
