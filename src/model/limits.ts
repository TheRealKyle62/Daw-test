// What the audio engine can hold. Checked before an edit is accepted, so nothing is ever cross-wired or dropped in silence.
// Must match MAXS, MAXBUS and MAXFX in engine/engine.cpp and MAX_STREAMS in audio/shared.ts.
import { MAIN_BUS, type Session } from './types';
import { groups, isWide } from '../audio/surround';
export const LIMITS = { strips: 320, buses: 160, fx: 4000, streams: 256, mods: 512 } as const;
export class CapacityError extends Error {}
/** null if it fits, otherwise what is over and by how much */
export function overLimit(s: Session): string | null {
  const live = s.tracks.filter(t => !t.inactive && t.type !== 'video' && t.type !== 'midi'), audio = live.filter(t => t.type === 'audio' || t.frozen).length, buses = s.buses.length + (s.buses.some(b => b.id === 'main') ? 0 : 1); let fx = 0; const fmts = new Map(s.buses.map(b => [b.id, b.format ?? 'stereo'] as const)); /* on a surround bus every effect runs once per pair of channels */ for (const t of live) { const f = t.type === 'aux' || t.type === 'folder' || t.type === 'master' ? fmts.get(t.input ?? (t.type === 'master' ? MAIN_BUS : '')) ?? 'stereo' : 'stereo', k = isWide(f as any) ? groups(f as any).length : 1; for (const i of t.inserts) if (i) fx += i.fx === 'script' || i.fx.startsWith('wam:') ? 1 : k; }
  const mods = live.reduce((n, t) => n + (Array.isArray(t.ext?.mods) ? (t.ext.mods as unknown[]).length : 0), 0); if (mods > LIMITS.mods) return `The mixer holds ${LIMITS.mods} modulators, and this would make ${mods}`;
  if (audio > LIMITS.streams) return `A session can play ${LIMITS.streams} audio tracks at once, and this would make ${audio}. Make some inactive first`;
  if (live.length > LIMITS.strips) return `The mixer holds ${LIMITS.strips} tracks, and this would make ${live.length}. Make some inactive first`;
  if (buses > LIMITS.buses) return `The mixer holds ${LIMITS.buses} buses, and this would make ${buses}. Remove some you don't use first`;
  if (fx > LIMITS.fx) return `The mixer holds ${LIMITS.fx} effects, and this would make ${fx}${fmts.size && [...fmts.values()].some(f => isWide(f as any)) ? ', counting one per pair of channels on surround buses' : ''}`; return null;
}
