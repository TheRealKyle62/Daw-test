// One rule for what is selected. The store applies it after every session or selection change, so no command meets a half-valid selection.
//   Object selection (objSel): one or more clips. The tracks are theirs and the range spans them.
//   Range selection: a time range (or a bare insertion) on tracks. selClips lists clips wholly inside it, never any other.
import { clipsOf, type Clip, type ID, type Session } from './types';
export interface Selection { selStart: number; selEnd: number; selTracks: ID[]; selClips: ID[]; objSel?: boolean }
export const SEL_KEYS = ['selStart', 'selEnd', 'selTracks', 'selClips', 'objSel'] as const;
const same = (a: readonly unknown[], b: readonly unknown[]) => a.length === b.length && a.every((x, i) => x === b[i]);
/** What to correct, or null when all is well. `was` is the selection before the change, which tells what the change meant: moving the range or the tracks lets go of selected clips, naming clips selects them. */
export function normaliseSelection(s: Session, u: Selection, was: Selection = u): Partial<Selection> | null {
  const n = (x: number) => (Number.isFinite(x) ? Math.max(0, Math.round(x)) : 0); let a = Math.min(n(u.selStart), n(u.selEnd)), b = Math.max(n(u.selStart), n(u.selEnd)); const live = new Set(s.tracks.map(t => t.id)); let tracks = [...new Set(u.selTracks)].filter(i => live.has(i)), clips: ID[] = [], obj = false;
  if (u.selClips.length) {
    const want = new Set(u.selClips), got: { c: Clip; t: ID }[] = []; for (const t of s.tracks) for (const c of clipsOf(t)) if (want.has(c.id)) got.push({ c, t: t.id });
    if (got.length) { const on = new Set(tracks), inside = got.filter(g => on.has(g.t) && g.c.start >= a && g.c.start + g.c.length <= b), named = u.selClips !== was.selClips, theirs = [...new Set(got.map(g => g.t))], lo = Math.min(...got.map(g => g.c.start)), hi = Math.max(...got.map(g => g.c.start + g.c.length));
      const moved = (u.selStart !== was.selStart || u.selEnd !== was.selEnd) && (a !== lo || b !== hi), retracked = u.selTracks !== was.selTracks && !(theirs.length === on.size && theirs.every(i => on.has(i)));
      if (named ? u.objSel || inside.length < got.length : u.objSel && !moved && !retracked) { obj = true; a = lo; b = hi; tracks = tracks.length === theirs.length && theirs.every(i => on.has(i)) ? tracks : theirs; clips = got.map(g => g.c.id); } else clips = inside.map(g => g.c.id); const o = u.selClips.filter((i, k) => u.selClips.indexOf(i) === k && clips.includes(i)); clips = o; } }
  const o: Partial<Selection> = {}; if (a !== u.selStart) o.selStart = a; if (b !== u.selEnd) o.selEnd = b; if (!same(tracks, u.selTracks)) o.selTracks = tracks; if (!same(clips, u.selClips)) o.selClips = clips; if (obj !== !!u.objSel) o.objSel = obj; return Object.keys(o).length ? o : null; }
