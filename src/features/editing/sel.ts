// What the user has selected, in the forms commands need.
import { isPlaying, locate, playhead } from '../../audio/engine';
import { edit, getSession, getUI, setUI } from '../../model/store';
import { clipsOf, type Clip, type ID, type Session } from '../../model/types';
import { cloneClip, endOf, expandGroups, expandTracks, type Clipboard } from './ops';
export const suspended = () => !!getUI().groupsSuspended;
/** Set the edit selection. Clips wholly inside become the selected clips. */
export function selectRange(a: number, b: number, tracks: ID[], move = true) { if (b < a) [a, b] = [b, a]; a = Math.max(0, Math.round(a)); b = Math.round(b); const s = getSession(), ids = expandTracks(s, tracks, suspended()), set = new Set(ids); const sel = b > a ? s.tracks.filter(t => set.has(t.id)).flatMap(t => clipsOf(t).filter(c => c.start >= a && endOf(c) <= b).map(c => c.id)) : []; setUI({ selStart: a, selEnd: b, selTracks: ids, selClips: sel, objSel: false }); if (move && !isPlaying()) locate(a); }
export function selectClips(ids: Iterable<ID>, move = true) { const s = getSession(), x = expandGroups(s, ids), cs: Clip[] = [], tr: ID[] = []; for (const t of s.tracks) { const m = clipsOf(t).filter(c => x.has(c.id)); if (m.length) { cs.push(...m); tr.push(t.id); } } if (!cs.length) { setUI({ selClips: [], objSel: false }); return; } const a = Math.min(...cs.map(c => c.start)), b = Math.max(...cs.map(endOf)); setUI({ selClips: cs.map(c => c.id), selTracks: tr, selStart: a, selEnd: b, objSel: true }); if (move && !isPlaying()) locate(a); }
/** clips that clip-level commands act on: selected ones, else any the range or cursor touches */
export function targets(): Set<ID> { const u = getUI(), s = getSession(); if (u.selClips.length) return expandGroups(s, u.selClips); const set = new Set(u.selTracks), b = Math.max(u.selEnd, u.selStart + 1); return new Set(s.tracks.filter(t => set.has(t.id)).flatMap(t => clipsOf(t).filter(c => c.start < b && endOf(c) > u.selStart).map(c => c.id))); }
export const targetClips = (): Clip[] => { const x = targets(); return getSession().tracks.flatMap(t => clipsOf(t).filter(c => x.has(c.id))); };
export const editTracks = () => expandTracks(getSession(), getUI().selTracks, suspended()); export const hasRange = () => getUI().selEnd > getUI().selStart && getUI().selTracks.length > 0; export const hasClips = () => targets().size > 0; export const cursor = () => (isPlaying() ? Math.round(playhead()) : getUI().selStart);
/** tracks whose main view is an automation lane are edited as automation only */
export const lanesOf = (ids: ID[]) => Object.fromEntries(ids.map(id => [id, getSession().tracks.find(t => t.id === id)?.viewLane || undefined])) as Record<ID, string | undefined>;
export function copyClips(s: Session, ids: Set<ID>, order: ID[]): Clipboard { const cs = s.tracks.flatMap(t => clipsOf(t).filter(c => ids.has(c.id))), a = Math.min(...cs.map(c => c.start)), b = Math.max(...cs.map(endOf)); return { len: b - a, tracks: order.map(id => ({ clips: clipsOf(s.tracks.find(t => t.id === id)!).filter(c => ids.has(c.id)).map(c => cloneClip(c, { start: c.start - a })), auto: {} })) }; }
export const editSel = (label: string, f: (s: Session, ids: Set<ID>) => void, key?: string) => { const x = targets(); if (x.size) edit(label, s => f(s, x), key); };
