// Sends the sounds that instruments need to the engine whenever a session's inserts change.
import { setFxData } from '../../audio/engine';
import { getSession, onSession } from '../../model/store';
import type { Insert } from '../../model/types';
import { interleave, readPCM } from '../../storage/files';
import { packZones, type SZone } from './zones';
const sent = new Map<string, string>(); let busy: Promise<void> = Promise.resolve(); export const samplesReady = () => busy;
async function pcm(id: string) { const m = getSession().media[id]; return m ? { d: interleave(await readPCM(m.file, m.channels, 0, m.length)), ch: m.channels } : null; }
async function load(x: Insert) { const e = (x.ext ?? {}) as any; const S = async (slot: number, id?: string) => { const k = `${x.id}/${slot}`; if (sent.get(k) === (id ?? '')) return; if (!id && !sent.has(k)) return; const p = id ? await pcm(id) : null; sent.set(k, id ?? ''); setFxData(x.id, slot, p?.d ?? new Float32Array(0), p?.ch ?? 1); };
  if (x.fx === 'sampler') { const z = (e.zones ?? []) as SZone[], ids = [...new Set(z.map(q => q.mediaId))]; for (const [i, id] of ids.entries()) await S(i, id); for (let i = ids.length; sent.get(`${x.id}/${i}`); i++) await S(i); const p = packZones(z, m => ids.indexOf(m)), k = `${x.id}/1000`, j = p.join(); if (sent.get(k) !== j && (z.length || sent.has(k))) { sent.set(k, j); setFxData(x.id, 1000, p, 1); } }
  else if (x.fx === 'drums') for (let i = 0; i < 16; i++) await S(i, e.pads?.[i]); else if (x.fx === 'granular' || x.fx === 'wavetable') await S(0, e.mediaId); }
let last = new Map<string, unknown>(); export function syncSamples() { const n = new Map<string, unknown>(), todo: Insert[] = []; for (const t of getSession().tracks) for (const x of t.inserts) if (x && /^(sampler|drums|granular|wavetable)$/.test(x.fx)) { n.set(x.id, x.ext); if (!last.has(x.id) || last.get(x.id) !== x.ext) todo.push(x); } last = n; if (todo.length) busy = busy.then(async () => { for (const x of todo) try { await load(x); } catch (e) { console.error('Instrument sound failed to load', e); } }); }
onSession(syncSamples);
