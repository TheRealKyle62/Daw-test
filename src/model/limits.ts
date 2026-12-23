// What the audio engine can hold. Checked before an edit is accepted, so nothing is ever cross-wired or dropped in silence.
// Must match MAXS, MAXBUS and MAXFX in engine/engine.cpp and MAX_STREAMS in audio/shared.ts.
import type { Session } from './types';
export const LIMITS = { strips: 320, buses: 160, fx: 4000, streams: 256 } as const;
export class CapacityError extends Error {}
/** null if it fits, otherwise what is over and by how much */
export function overLimit(s: Session): string | null {
  const live = s.tracks.filter(t => !t.inactive && t.type !== 'video' && t.type !== 'midi'), audio = live.filter(t => t.type === 'audio' || t.frozen).length, buses = s.buses.length + (s.buses.some(b => b.id === 'main') ? 0 : 1); let fx = 0; for (const t of live) for (const i of t.inserts) if (i) fx++;
  if (audio > LIMITS.streams) return `A session can play ${LIMITS.streams} audio tracks at once, and this would make ${audio}. Make some inactive first`;
  if (live.length > LIMITS.strips) return `The mixer holds ${LIMITS.strips} tracks, and this would make ${live.length}. Make some inactive first`;
  if (buses > LIMITS.buses) return `The mixer holds ${LIMITS.buses} buses, and this would make ${buses}. Remove some you don't use first`;
  if (fx > LIMITS.fx) return `The mixer holds ${LIMITS.fx} effects, and this would make ${fx}`; return null;
}
