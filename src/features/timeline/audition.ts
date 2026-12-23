// Listening to another playlist. Only the player hears it: the session, and so what is saved, bounced and undone, stays as it is.
import { isPlaying, isStarting, onEngine, play, refresh, setOverlay, stop } from '../../audio/engine';
import { getUI, setUI } from '../../model/store';
import type { ID, Session } from '../../model/types';
let now: { id: ID; pl: ID } | null = null, c0: { s: Session; now: unknown; out: Session } | null = null;
/** The session as it sounds while a playlist is auditioned */
export function withTake(s: Session, a: { id: ID; pl: ID }): Session { const t = s.tracks.find(q => q.id === a.id), i = t ? t.playlists.findIndex(p => p.id === a.pl) : -1; return !t || i < 0 || i === t.active ? s : { ...s, tracks: s.tracks.map(q => (q === t ? { ...q, active: i } : q)) }; }
setOverlay(s => { if (!now) return s; if (c0?.s !== s || c0.now !== now) c0 = { s, now, out: withTake(s, now) }; return c0.out; });
const set = (n: typeof now) => { if (now === n) return; now = n; setUI({ auditioning: n ? `${n.id}/${n.pl}` : undefined }); refresh(); };
onEngine('transport', () => { if (now && !isPlaying() && !isStarting()) set(null); });
/** Plays a take from the insertion. The same one again stops; another one takes over where playback is. */
export function audition(id: ID, pl: ID) { if (now?.id === id && now.pl === pl) { stop(); set(null); return; } const on = !!now && (isPlaying() || isStarting()); set({ id, pl }); if (!on) void play({ from: getUI().selStart }); }
