// Shared-memory layouts and messages between the main thread, worklet and streaming worker.
import type { GraphSpec } from './graph'; import type { MonSpec } from './host';
export const RING = 1 << 17, RMASK = RING - 1, MAX_STREAMS = 256, REC_RING = 1 << 18, REC_CH = 8, MAXS = 320;
/** Int32 indices in the control buffer */
export const C = { playing: 0, gen: 1, readK: 2, underruns: 3, recK: 4, recWritten: 5, load: 6, recording: 7, blockSeq: 8, writeK: 16 } as const;
export const CTRL_BYTES = (16 + MAX_STREAMS) * 4;
/** Float64: 0 playhead sample, 1 context time of that sample, 2 engine latency. Float32 meters follow at byte 64: 320 strips x [peakL, peakR, rmsL, rmsR] */
export const STATE_BYTES = 64 + MAXS * 16 + MAXS * 96; /** then 320 x 24 floats: 12 peaks and 12 RMS for strips wider than stereo */ export const WIDE_AT = MAXS * 4;
/** rate: playback speed, 1 = normal, negative = reverse. Loops apply only at rate 1. */
export interface LoopSpec { start: number; ls: number; le: number; rate?: number; /** samples after the start at which the clips end and only tails are left */ end?: number }
export const BRIDGES = 8;
/** Worklet outputs after the main one and the bridges: two stereo cue mixes, then the main bus on up to 12 separate speakers */ export const CUES = 2, OUT_CUE = 1 + BRIDGES, OUT_WIDE = OUT_CUE + CUES, OUTS = OUT_WIDE + 1;
/** What each channel of the record ring captures: a device input channel, or one side of a mixer bus */
export type RecSrc = { in: number } | { bus: number; side: 0 | 1 };
export type ToWorklet =
  | { t: 'init'; mod: WebAssembly.Module; ctrl: SharedArrayBuffer; state: SharedArrayBuffer; rec: SharedArrayBuffer }
  | { t: 'graph'; g: GraphSpec } | { t: 'rings'; rings: Record<string, { sab: SharedArrayBuffer; idx: number }> }
  | { t: 'param'; id: string; target: number; v: number } | { t: 'play'; gen: number; loop: LoopSpec; rec: boolean; punch?: [number, number]; countIn: number; recSrc?: RecSrc[] } | { t: 'stop' } | { t: 'loop'; /** sample of this run where the new loop takes over */ at: number; loop: LoopSpec }
  | { t: 'click'; on: boolean; beats: Float64Array; gain: number; sound?: number; accent?: boolean; to?: string | null } | { t: 'note'; id: string; type: number; a: number; b: number }
  | { t: 'fxdata'; id: string; slot: number; pcm: Float32Array; ch: number } | { t: 'watch'; ids: string[]; /** effects whose input and output are measured too */ taps?: string[] } | { t: 'reset' } | { t: 'mon'; m: MonSpec; /** bus id per cue output */ cues: (string | null)[]; /** feed the separate speaker outputs */ wide: boolean };
export type FromWorklet = { t: 'ready' } | { t: 'viz'; gr: Record<string, number>; viz: Record<string, Float32Array>; taps?: Record<string, Float32Array>; inputs: number[]; bad?: string; mods?: Record<string, number> } | { t: 'error'; msg: string } | { t: 'latency'; samples: number; buses: number[]; strips: Record<string, [own: number, added: number, slot: number]> } | { t: 'script'; id: string; msg: string } | { t: 'bparam'; p: number[][] };
export interface StreamTrack { id: string; clips: import('../model/types').Clip[] }
export type ToStream =
  | { t: 'init'; ctrl: SharedArrayBuffer; rec: SharedArrayBuffer } | { t: 'tracks'; sr: number; tracks: StreamTrack[]; media: Record<string, { file: string; channels: number; length: number }> }
  | { t: 'prepare'; gen: number; loop: LoopSpec } | { t: 'halt' } | { t: 'quit' } | { t: 'loop'; at: number; loop: LoopSpec }
  | { t: 'recStart'; files: { file: string; chans: number[] }[] } | { t: 'recStop' } | { t: 'closeFile'; file: string };
export type FromStream = { t: 'rings'; rings: Record<string, { sab: SharedArrayBuffer; idx: number }> } | { t: 'prepared'; gen: number } | { t: 'recDone'; samples: number } | { t: 'recLost'; samples: number } | { t: 'closed'; file: string } | { t: 'error'; msg: string };
