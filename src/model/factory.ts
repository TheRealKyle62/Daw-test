import { MAIN_BUS, type Clip, type Session, type Track, type TrackType } from './types';
export const uid = () => crypto.randomUUID().replace(/-/g, '').slice(0, 12);
export const TRACK_COLORS = ['#5b8dd9', '#4aa6a0', '#6fae5c', '#c2a23a', '#cf7a3f', '#c95b62', '#b365a8', '#7d74cf', '#7f8a99', '#a8805a'];
export function makeTrack(type: TrackType, name: string, p: Partial<Track> = {}): Track {
  return { id: uid(), name, type, color: TRACK_COLORS[0], channels: 2, height: 84, playlists: [{ id: uid(), name: `${name}.01`, clips: [] }], active: 0, volume: 0, pan: p.channels === 1 ? 0 : -1, panR: 1, width: 1, trim: 0, mute: false, solo: false, inserts: Array(10).fill(null), sends: Array(10).fill(null), output: type === 'vca' || type === 'video' || type === 'folder' || type === 'master' ? null : MAIN_BUS, input: type === 'master' ? MAIN_BUS : null, auto: {}, autoMode: 'read', timebase: type === 'midi' || type === 'instrument' ? 'ticks' : 'samples', ...p };
}
export function makeClip(p: Partial<Clip> & Pick<Clip, 'start' | 'length'>): Clip { return { id: uid(), kind: 'audio', name: 'Clip', mediaId: null, offset: 0, gain: 0, fadeIn: { len: 0, shape: 'power' }, fadeOut: { len: 0, shape: 'power' }, ...p }; }
export function makeSession(p: Partial<Session> = {}): Session {
  return { version: 1, id: uid(), name: 'Untitled', sampleRate: 48000, bitDepth: 24, frameRate: { num: 25, den: 1, drop: false }, startFrame: 0, tracks: [makeTrack('master', 'Master', { color: '#7f8a99' })], media: {}, buses: [{ id: MAIN_BUS, name: 'Main Out' }], markers: [], groups: [], tempo: [{ tick: 0, bpm: 120 }], meter: [{ bar: 0, num: 4, den: 4 }], notes: '', created: Date.now(), ext: {}, ...p };
}
