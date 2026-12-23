// Ready-made ways in for someone new: a session with the right tracks and panels already open.
import { defaults } from '../fx/registry';
import { patternNotes, type Pattern } from '../features/midi/ops';
import { makeClip, makeSession, makeTrack, TRACK_COLORS as C, uid } from '../model/factory';
import { getSession, setUI } from '../model/store';
import type { Session, Track } from '../model/types';
import { newSession } from '../storage/session';
import { templates } from './templates';
const inst = (name: string, fx: string, color: string, volume = 0): Track => { const t = makeTrack('instrument', name, { color, volume }); t.inserts[0] = { id: uid(), fx, params: defaults(fx), bypass: false }; return t; };
/** kick, snare and closed hat of the drum machine, one bar of sixteenths */
const BEAT = (): Pattern => { const on = (p: number, at: number[], v = 100) => ({ p, s: Array.from({ length: 16 }, (_, i) => (at.includes(i) ? { v } : null)) }); return { steps: 16, grid: 240, swing: 50, rows: [on(36, [0, 6, 8]), on(38, [4, 12]), on(39, []), on(42, [0, 2, 4, 6, 8, 10, 12, 14], 70), on(46, []), on(37, []), on(43, []), on(49, [])] }; };
export interface Starter { id: string; title: string; text: string; name: string; make: () => { session: Partial<Session>; then: () => void } }
export const starters: Starter[] = [
  { id: 'beat', title: 'Make a beat', text: 'A drum pattern to change, with a bass and keys ready to play', name: 'Beat', make: () => { const bar = 96000, p = BEAT(), d = inst('Drums', 'drums', C[4]), clip = makeClip({ kind: 'midi', name: 'Beat', start: 0, length: bar * 4, loopLen: bar, notes: patternNotes(p), ext: { steps: p } }); d.playlists[0].clips = [clip]; return { session: { tracks: [d, inst('Bass', 'synth', C[0], -6), inst('Keys', 'epiano', C[1], -6), ...makeSession().tracks] }, then: () => setUI({ panels: ['steps'], dock_bottom: 'steps', selTracks: [d.id], selClips: [clip.id], midiClip: clip.id, selStart: 0, selEnd: bar * 4, loop: true, zoom: 440 }) }; } },
  { id: 'record', title: 'Record something', text: 'A track that is armed, with your microphone settings beside it', name: 'Recording', make: () => { const t = makeTrack('audio', 'Take', { channels: 1, pan: 0, color: C[5], height: 140 }); return { session: { tracks: [t, ...makeSession().tracks] }, then: () => setUI({ panels: ['record'], dock_right: 'record', selTracks: [t.id], armed: { [t.id]: true } }) }; } },
  { id: 'picture', title: 'Work to picture', text: 'Dialogue, Foley, effects and music tracks, with a video window', name: 'Picture', make: () => ({ session: templates.find(t => t.id === 'post')!.make(), then: () => setUI({ panels: ['video-docked'], dock_right: 'video-docked' }) }) },
];
export async function start(s: Starter, name: string) { const { session, then } = s.make(); await newSession({ ...session, name }); if (getSession().name === name) then(); }
