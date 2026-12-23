// Session data. Plain JSON, treated as immutable: change it only through edit() in store.ts.
import type { Fold, Format, PanLaw, Sur } from '../audio/surround';
export type ID = string;
export type TrackType = 'audio' | 'aux' | 'master' | 'vca' | 'folder' | 'midi' | 'instrument' | 'video';
export type FadeShape = 'linear' | 'power' | 's' | 'exp' | 'log';
export type AutoMode = 'off' | 'read' | 'touch' | 'latch' | 'touchlatch' | 'write' | 'trim';
export type Curve = 'linear' | 'hold' | 's' | 'exp';
export interface FrameRate { num: number; den: number; drop: boolean }
/** `t` ticks from clip start, `d` ticks long, pitch 0-127, velocity 1-127 */
export interface ExprPoint { t: number; v: number } export type ExprKey = 'bend' | 'press' | 'timbre';
export interface Note { id: ID; t: number; d: number; p: number; v: number; mute?: boolean; prob?: number; /** per-note expression, see model/expr.ts */ expr?: Partial<Record<ExprKey, ExprPoint[]>> }
/** cc 0-127, or 128 = pitch bend (-1..1), 129 = channel pressure (0..1). cc values 0-127 */
export interface CC { t: number; cc: number; v: number }
export interface Fade { len: number; shape: FadeShape }
export interface Clip {
  id: ID; kind: 'audio' | 'midi' | 'video'; name: string; mediaId: ID | null;
  /** timeline position, media offset and length, all in session samples */
  start: number; offset: number; length: number;
  gain: number; /** clip gain line: t = samples from clip start, db */ gainLine?: { t: number; db: number }[];
  fadeIn: Fade; fadeOut: Fade; mute?: boolean; lock?: boolean; color?: string; groupId?: ID;
  /** sync point, samples from clip start */ sync?: number;
  /** repeats the first `loopLen` samples of the clip to fill `length` */ loopLen?: number;
  notes?: Note[]; cc?: CC[]; rating?: number; ext?: Record<string, unknown>;
}
export interface Playlist { id: ID; name: string; clips: Clip[]; rating?: number }
export interface Insert { id: ID; fx: string; params: number[]; bypass: boolean; sidechain?: ID; preset?: string; /** effect-specific data, e.g. media ids for samples or impulse responses */ ext?: Record<string, unknown> }
export interface Send { id: ID; bus: ID; level: number; pan: number; mute: boolean; pre: boolean }
export interface AutoPoint { t: number; v: number; c?: Curve }
export interface Lane { points: AutoPoint[]; suspended?: boolean }
export interface Track {
  id: ID; name: string; type: TrackType; color: string; channels: 1 | 2; height: number;
  playlists: Playlist[]; active: number;
  volume: number; pan: number; panR: number; width: number; trim: number; mute: boolean; solo: boolean; soloSafe?: boolean;
  inserts: (Insert | null)[]; sends: (Send | null)[];
  /** bus id. aux/master read from `input`, everything else is a bus id or null for none */
  output: ID | null; input: ID | null; /** extra destinations besides `output` */ outs?: ID[]; /** manual delay in samples; negative plays earlier */ delay?: number; /** surround position, used when the output is wider than stereo */ sur?: Partial<Sur>; /** recording input: device channel index(es) */ recInput?: number[];
  auto: Record<string, Lane>; autoMode: AutoMode; vca?: ID; parent?: ID; hidden?: boolean; inactive?: boolean; pinned?: boolean;
  /** when frozen: media rendered through inserts, played instead of clips */ frozen?: { mediaId: ID; start: number };
  timebase: 'samples' | 'ticks'; comments?: string; viewLane?: string; /** automation lanes shown under the track */ lanes?: string[]; collapsed?: boolean; ext?: Record<string, unknown>;
}
export interface Bus { id: ID; name: string; /** stereo when missing */ format?: Format; /** a headphone mix, see Monitoring */ cue?: boolean }
export interface Media { id: ID; name: string; kind: 'audio' | 'video'; /** samples at session rate */ length: number; channels: number; sampleRate: number; origTimestamp?: number; file: string; hash?: string; meta?: Record<string, string>; video?: { width: number; height: number; fps: number; codec: string; durationSec: number } }
export interface Marker { id: ID; num: number; name: string; t: number; color?: string; end?: number; trackId?: ID; ext?: Record<string, unknown> }
export interface TempoPoint { tick: number; bpm: number; ramp?: boolean }
export interface MeterPoint { bar: number; num: number; den: number }
export interface Group { id: ID; name: string; tracks: ID[]; edit: boolean; mix: boolean; active: boolean; color: string }
export interface Session {
  version: 1; id: ID; name: string; sampleRate: number; bitDepth: 16 | 24 | 32; frameRate: FrameRate; /** timecode label at sample 0, in frames */ startFrame: number;
  tracks: Track[]; media: Record<ID, Media>; buses: Bus[]; markers: Marker[]; groups: Group[];
  tempo: TempoPoint[]; meter: MeterPoint[]; notes: string; created: number; /** how far a centred sound drops, default 3 dB */ panLaw?: PanLaw; /** fold-down levels, see audio/surround.ts */ fold?: Partial<Fold>;
  /** feature data that isn't core: ADR cues, loudness targets, etc. */ ext: Record<string, any>;
}
export const PPQ = 960;
export const MAIN_BUS = 'main';
export const clipsOf = (t: Track): Clip[] => t.playlists[t.active]?.clips ?? [];
