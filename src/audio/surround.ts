// Surround formats, fold-down, panning and ambisonic encoding. Pure maths, shared by the engine host, the interface, bounce and tests.
// Channel order everywhere (buses, meters, files) is the WAV order: L R C LFE, then rear, then side, then top front, top back.
export type Format = 'stereo' | 'lcr' | 'quad' | '5.1' | '7.1' | '5.1.4' | '7.1.4';
/** Ls/Rs = the only surrounds (5.1, quad). Lss/Rss = sides and Lrs/Rrs = rears (7.1) */
export type Speaker = 'L' | 'R' | 'C' | 'LFE' | 'Ls' | 'Rs' | 'Lss' | 'Rss' | 'Lrs' | 'Rrs' | 'Tfl' | 'Tfr' | 'Tbl' | 'Tbr';
/** index = the engine's speaker number */ export const SPK: Speaker[] = ['L', 'R', 'C', 'LFE', 'Ls', 'Rs', 'Lss', 'Rss', 'Lrs', 'Rrs', 'Tfl', 'Tfr', 'Tbl', 'Tbr'];
/** name, channel order, and the WAV speaker mask. Order in this list = the engine's format number */
export const FORMATS: { id: Format; name: string; ch: Speaker[]; mask: number }[] = [
  { id: 'stereo', name: 'Stereo', ch: ['L', 'R'], mask: 0x3 }, { id: 'lcr', name: 'LCR', ch: ['L', 'R', 'C'], mask: 0x7 }, { id: 'quad', name: 'Quad', ch: ['L', 'R', 'Ls', 'Rs'], mask: 0x33 },
  { id: '5.1', name: '5.1', ch: ['L', 'R', 'C', 'LFE', 'Ls', 'Rs'], mask: 0x3f }, { id: '7.1', name: '7.1', ch: ['L', 'R', 'C', 'LFE', 'Lrs', 'Rrs', 'Lss', 'Rss'], mask: 0x63f },
  { id: '5.1.4', name: '5.1.4', ch: ['L', 'R', 'C', 'LFE', 'Ls', 'Rs', 'Tfl', 'Tfr', 'Tbl', 'Tbr'], mask: 0x2d03f }, { id: '7.1.4', name: '7.1.4', ch: ['L', 'R', 'C', 'LFE', 'Lrs', 'Rrs', 'Lss', 'Rss', 'Tfl', 'Tfr', 'Tbl', 'Tbr'], mask: 0x2d63f } ];
export const MAXCH = 12; const by = new Map(FORMATS.map((f, i) => [f.id, { ...f, i }])); export const fmt = (f?: Format | null) => by.get(f ?? 'stereo') ?? by.get('stereo')!; export const width = (f?: Format | null) => fmt(f).ch.length; export const isWide = (f?: Format | null) => width(f) > 2;
/** Room position of each speaker: x left to right, y back to front, z floor to ceiling. The panner works in this box. */
export const POS: Record<Speaker, [number, number, number]> = { L: [-1, 1, 0], R: [1, 1, 0], C: [0, 1, 0], LFE: [0, 1, 0], Ls: [-1, -1, 0], Rs: [1, -1, 0], Lss: [-1, 0, 0], Rss: [1, 0, 0], Lrs: [-1, -1, 0], Rrs: [1, -1, 0], Tfl: [-1, 0.5, 1], Tfr: [1, 0.5, 1], Tbl: [-1, -0.5, 1], Tbr: [1, -0.5, 1] };
/** Azimuth (degrees, positive to the left) and elevation, for binaural and ambisonics. ITU-R BS.775 and BS.2051 angles. */
export const DIR: Record<Speaker, [number, number]> = { L: [30, 0], R: [-30, 0], C: [0, 0], LFE: [0, 0], Ls: [110, 0], Rs: [-110, 0], Lss: [90, 0], Rss: [-90, 0], Lrs: [135, 0], Rrs: [-135, 0], Tfl: [45, 45], Tfr: [-45, 45], Tbl: [135, 45], Tbr: [-135, 45] };
/** BS.1770-4 channel weights: +1.5 dB for sound from the sides at ear height, nothing for the LFE */
export const loudWeights = (f: Format) => fmt(f).ch.map(c => { if (c === 'LFE') return 0; const [a, e] = DIR[c]; return Math.abs(a) >= 60 && Math.abs(a) <= 120 && e < 30 ? 1.41 : 1; });
/** Stereo effects on a wide bus run once per group: these channel indexes. C and LFE run on their own. */
export function groups(f: Format): number[][] { const c = fmt(f).ch, o: number[][] = []; for (let i = 0; i < c.length; i++) if (c[i] === 'C' || c[i] === 'LFE') o.push([i]); else { o.push([i, i + 1]); i++; } return o; }
/** Fold-down levels in dB. -144 = off. Defaults follow ITU-R BS.775: centre and surrounds at -3 dB, LFE left out. */
export interface Fold { c: number; sur: number; rear: number; top: number; lfe: number; trim: number } export const FOLD: Fold = { c: -3.0103, sur: -3.0103, rear: -3.0103, top: -3.0103, lfe: -144, trim: 0 };
const db = (d: number) => (d <= -144 ? 0 : 10 ** (d / 20));
/** Matrix [to channel * from.length + from channel]. Speakers both sides share pass straight through; the rest go to the nearest ones by the fold levels. */
export function convert(a: Format, b: Format, o: Partial<Fold> = {}): Float32Array {
  const f = { ...FOLD, ...o }, A = fmt(a).ch, B = fmt(b).ch, m = new Float32Array(A.length * B.length), has = (s: Speaker) => B.includes(s), add = (s: Speaker, j: number, g: number) => { m[B.indexOf(s) * A.length + j] += g; }; if (a === b) { A.forEach((s, j) => add(s, j, 1)); return m; }
  const c = db(f.c), su = db(f.sur), re = db(f.rear), tp = db(f.top), lf = db(f.lfe), wide = A.length > B.length ? db(f.trim) : 1;
  A.forEach((s, j) => { if (has(s)) return add(s, j, wide); const r = s.startsWith('R') || s.endsWith('r'), F: Speaker = r ? 'R' : 'L';
    if (s === 'C') { add('L', j, c * wide); add('R', j, c * wide); } else if (s === 'LFE') { if (lf) { add('L', j, lf * wide); add('R', j, lf * wide); } }
    else if (s[0] === 'T') { const back = s[1] === 'b', k = (back ? [r ? 'Rs' : 'Ls', r ? 'Rrs' : 'Lrs', F] : [F]) as Speaker[]; add(k.find(has)!, j, tp * wide); }
    else { const one = (r ? 'Rs' : 'Ls') as Speaker, both = A.includes('Lrs'); if (has(one)) add(one, j, re * wide); else if (has('Lss')) { add(r ? 'Rss' : 'Lss', j, Math.SQRT1_2); add(r ? 'Rrs' : 'Lrs', j, Math.SQRT1_2); } else add(F, j, (both && s.endsWith('rs') ? su * re * Math.SQRT2 : su) * wide); } });
  return m;
}
/** x -1 left..1 right, y -1 back..1 front, z 0 ear height..1 ceiling, div 0..1, ctr 0..1 how much uses the centre speaker, lfe dB, spread 0..1 (stereo tracks) */
export interface Sur { x: number; y: number; z: number; div: number; ctr: number; lfe: number; spread: number } export const SUR: Sur = { x: 0, y: 1, z: 0, div: 0, ctr: 1, lfe: -144, spread: 1 };
export const SUR_KEYS = ['x', 'y', 'z', 'div', 'ctr', 'lfe', 'spread'] as const;
/** Constant-power gain per speaker for a point source. The engine has the same maths in C++; a test holds them together. */
export function panGains(f: Format, p: Sur): number[] {
  const c = fmt(f).ch, w = c.map(() => 0), cl = (v: number, a: number, b: number) => Math.min(b, Math.max(a, v)), split = (u: number): [number, number] => (u <= 0 ? [1, 0] : u >= 1 ? [0, 1] : [Math.cos((u * Math.PI) / 2) ** 2, Math.sin((u * Math.PI) / 2) ** 2]); const x = cl(p.x, -1, 1), y = cl(p.y, -1, 1), top = c.includes('Tfl'), [pb, pt] = top ? split(cl(p.z, 0, 1)) : [1, 0], put = (s: Speaker, v: number) => { w[c.indexOf(s)] += v; };
  const row = (l: Speaker, r: Speaker, g: number, front = false) => { if (!g) return; const [a, b] = split((x + 1) / 2), k = front && c.includes('C') ? cl(p.ctr, 0, 1) : 0; put(l, g * a * (1 - k)); put(r, g * b * (1 - k)); if (k) { const [q, s] = split(x < 0 ? x + 1 : x); if (x < 0) { put(l, g * k * q); put('C', g * k * s); } else { put('C', g * k * q); put(r, g * k * s); } } };
  if (c.includes('Lss')) { const [a, b] = split(y >= 0 ? 1 - y : -y); if (y >= 0) { row('L', 'R', pb * a, true); row('Lss', 'Rss', pb * b); } else { row('Lss', 'Rss', pb * a); row('Lrs', 'Rrs', pb * b); } } else if (c.includes('Ls')) { const [a, b] = split((1 - y) / 2); row('L', 'R', pb * a, true); row('Ls', 'Rs', pb * b); } else row('L', 'R', pb, true);
  if (pt) { const [a, b] = split(0.5 - y); row('Tfl', 'Tfr', pt * a); row('Tbl', 'Tbr', pt * b); } const d = cl(p.div, 0, 1); if (d) { const bed = c.filter(s => s[0] !== 'T' && s !== 'LFE').length; c.forEach((s, i) => { if (s !== 'LFE') w[i] = w[i] * (1 - d) + (d * (s[0] === 'T' ? pt / 4 : pb / bed)); }); } const g = w.map(Math.sqrt); const lf = c.indexOf('LFE'); if (lf >= 0) g[lf] = db(p.lfe); return g;
}
/** Real spherical harmonics in AmbiX form (ACN order, SN3D weights) for one direction, order 1 to 3 */
export function sh(order: number, azDeg: number, elDeg: number): number[] { const a = (azDeg * Math.PI) / 180, e = (elDeg * Math.PI) / 180, x = Math.cos(a) * Math.cos(e), y = Math.sin(a) * Math.cos(e), z = Math.sin(e), s3 = Math.sqrt(3), o = [1, y, z, x]; if (order >= 2) o.push(s3 * x * y, s3 * y * z, (3 * z * z - 1) / 2, s3 * x * z, (s3 / 2) * (x * x - y * y)); if (order >= 3) { const a3 = Math.sqrt(5 / 8), b3 = Math.sqrt(15), c3 = Math.sqrt(3 / 8); o.push(a3 * y * (3 * x * x - y * y), b3 * x * y * z, c3 * y * (5 * z * z - 1), (z * (5 * z * z - 3)) / 2, c3 * x * (5 * z * z - 1), (b3 / 2) * z * (x * x - y * y), a3 * x * (x * x - 3 * y * y)); } return o; }
/** Encodes a speaker layout into AmbiX: each channel becomes a sound arriving from its speaker. The LFE has no direction, so it is left out. */
export function ambiMatrix(f: Format, order: number): Float32Array { const c = fmt(f).ch, n = (order + 1) ** 2, m = new Float32Array(n * c.length); c.forEach((s, j) => { if (s !== 'LFE') sh(order, ...DIR[s]).forEach((g, i) => { m[i * c.length + j] = g; }); }); return m; }
/** What a render tap is turned into: a speaker format, or AmbiX of order 1 to 3 */ export type TapOut = Format | 'ambi1' | 'ambi2' | 'ambi3'; export const tapWidth = (t: TapOut) => (t.startsWith('ambi') ? (+t[4] + 1) ** 2 : width(t as Format)); export const tapMatrix = (from: Format, to: TapOut, fold?: Partial<Fold>) => (to.startsWith('ambi') ? ambiMatrix(from, +to[4]) : convert(from, to as Format, fold));
/** Pan laws: how far a centred mono sound drops. The exponent is applied to the -3 dB sine law. */
export const PAN_LAWS = [2.5, 3, 4.5, 6] as const; export type PanLaw = (typeof PAN_LAWS)[number]; export const lawExp = (l?: PanLaw) => (l === 2.5 ? 2.5 / 3.0103 : l === 4.5 ? 1.5 : l === 6 ? 2 : 1);
/** [left, right] gain of a mono sound at pan -1..1 */ export const panLR = (p: number, l?: PanLaw): [number, number] => { const a = ((Math.min(1, Math.max(-1, p)) + 1) * Math.PI) / 4, e = lawExp(l); return [Math.max(0, Math.cos(a)) ** e, Math.sin(a) ** e]; };
