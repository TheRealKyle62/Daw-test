// Waiting without hanging: every step of starting playback has a limit and a plain message.
/** Settles with p, or fails with `msg` after `ms` */
export const within = <T,>(p: Promise<T>, ms: number, msg: string): Promise<T> => new Promise((res, rej) => { const t = setTimeout(() => rej(new Error(msg)), ms); p.then(v => { clearTimeout(t); res(v); }, e => { clearTimeout(t); rej(e); }); });
/** A play that was stopped or replaced before it began. Nobody needs telling. */
export class Cancelled extends Error { constructor() { super('Cancelled'); } }
/** What is safe to read from a ring the writer may have lapped: the next sample to read, and how many were overwritten before it. `keep` leaves room for the writer to carry on meanwhile. */
export function ringSpan(read: number, write: number, size: number, keep: number): { from: number; lost: number } { const lost = Math.max(0, write - read - (size - keep)); return { from: read + lost, lost }; }
