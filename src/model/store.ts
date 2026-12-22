// Single source of truth. Undo works by keeping earlier immutable sessions, so every edit() is undoable for free.
import { produce, setAutoFreeze } from 'immer';
import { useSyncExternalStore } from 'react';
import { makeSession } from './factory';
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
  panels: string[]; theme: 'dark' | 'light'; toast: { msg: string; kind: 'info' | 'error'; id: number } | null; dirty: boolean;
  [k: string]: any;
}
export const initialUI: UIState = { selStart: 0, selEnd: 0, selTracks: [], selClips: [], armed: {}, monitor: {}, view: 'edit', zoom: 512, scroll: 0, editMode: 'slip', tool: 'smart', trimMode: 'standard', grid: '1/4', nudge: 'frame', mainFormat: 'bars', subFormat: 'minsec', loop: false, preRoll: 2, postRoll: 2, preRollOn: false, postRollOn: false, click: false, countIn: 0, follow: 'page', insertionFollows: false, panels: [], theme: 'dark', toast: null, dirty: false };
let session: Session = makeSession(); let ui: UIState = { ...initialUI };
interface Hist { label: string; session: Session; key?: string; at: number }
let past: Hist[] = [], future: Hist[] = []; let histVersion = 0;
const sL = new Set<L>(), uL = new Set<L>();
export const getSession = () => session; export const getUI = () => ui;
export const onSession = (f: L) => (sL.add(f), () => void sL.delete(f)); export const onUI = (f: L) => (uL.add(f), () => void uL.delete(f));
export function setUI(p: Partial<UIState> | ((u: UIState) => Partial<UIState>)) { ui = { ...ui, ...(typeof p === 'function' ? p(ui) : p) }; uL.forEach(f => f()); }
/** Change the session. Calls sharing a `key` within 1.2 s merge into one undo step: use it for drags. */
export function edit(label: string, fn: (s: Session) => void, key?: string) {
  const next = produce(session, d => { fn(d as Session); }); if (next === session) return;
  const last = past[past.length - 1], now = Date.now();
  if (key && last && last.key === key && now - last.at < 1200) last.at = now; else { past.push({ label, session, key, at: now }); if (past.length > 500) past.shift(); }
  future = []; session = next; histVersion++; if (!ui.dirty) setUI({ dirty: true }); sL.forEach(f => f());
}
/** Change without an undo step: automation writes in progress, waveform cache info, track heights */
export function editSilent(fn: (s: Session) => void) { const n = produce(session, d => { fn(d as Session); }); if (n !== session) { session = n; sL.forEach(f => f()); } }
export function undo() { const h = past.pop(); if (!h) return; future.push({ label: h.label, session, at: 0 }); session = h.session; histVersion++; setUI({ dirty: true }); sL.forEach(f => f()); }
export function redo() { const h = future.pop(); if (!h) return; past.push({ label: h.label, session, at: 0 }); session = h.session; histVersion++; setUI({ dirty: true }); sL.forEach(f => f()); }
export const history = () => ({ past: past.map(h => h.label), future: future.map(h => h.label).reverse(), version: histVersion });
/** negative = undo n steps, positive = redo n steps */
export function jumpHistory(n: number) { while (n < 0) { undo(); n++; } while (n > 0) { redo(); n--; } }
export function loadSession(s: Session) { session = s; past = []; future = []; histVersion++; ui = { ...ui, selStart: 0, selEnd: 0, selTracks: [], selClips: [], armed: {}, monitor: {}, scroll: 0, dirty: false }; uL.forEach(f => f()); sL.forEach(f => f()); }
function shallow(a: any, b: any) { if (Object.is(a, b)) return true; if (Array.isArray(a) && Array.isArray(b)) return a.length === b.length && a.every((x, i) => Object.is(x, b[i])); return false; }
function hook<S, T>(sub: (f: L) => () => void, get: () => S) { return (sel: (s: S) => T): T => { let last: { v: T } | null = null; const snap = () => { const v = sel(get()); if (last && shallow(last.v, v)) return last.v; last = { v }; return v; }; return useSyncExternalStore(sub, snap); }; }
/** React: re-renders only when the selected value changes. Arrays compare element by element. */
export const useSession = <T,>(sel: (s: Session) => T): T => hook<Session, T>(onSession, getSession)(sel);
export const useUI = <T,>(sel: (s: UIState) => T): T => hook<UIState, T>(onUI, getUI)(sel);
export const trackOf = (s: Session, id: ID) => s.tracks.find(t => t.id === id);
export { clipsOf } from './types';
export function findClip(s: Session, id: ID): { track: Track; clip: Clip } | null { for (const t of s.tracks) for (const c of clipsOf(t)) if (c.id === id) return { track: t, clip: c }; return null; }
export function toast(msg: string, kind: 'info' | 'error' = 'info') { setUI({ toast: { msg, kind, id: Date.now() } }); }
