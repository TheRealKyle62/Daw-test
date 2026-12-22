// Media files are raw interleaved 32-bit float at the session rate, stored in the browser's private file system.
// Raw audio has no header to repair, so a recording survives a crash up to its last write.
export const root = () => navigator.storage.getDirectory();
export async function dir(path: string, create = true) { let d = await root(); for (const p of path.split('/').filter(Boolean)) d = await d.getDirectoryHandle(p, { create }); return d; }
const split = (p: string) => { const i = p.lastIndexOf('/'); return [p.slice(0, Math.max(i, 0)), p.slice(i + 1)] as const; };
export async function writeFile(path: string, data: BufferSource | Blob | string) { const [d, n] = split(path); const f = await (await dir(d)).getFileHandle(n, { create: true }); const w = await f.createWritable(); await w.write(data as any); await w.close(); }
export async function readFile(path: string): Promise<File | null> { try { const [d, n] = split(path); return await (await (await dir(d, false)).getFileHandle(n)).getFile(); } catch { return null; } }
export async function removePath(path: string) { try { const [d, n] = split(path); await (await dir(d, false)).removeEntry(n, { recursive: true }); } catch { /* already gone */ } }
export async function list(path: string): Promise<{ name: string; kind: string }[]> { try { const out = []; for await (const [name, h] of (await dir(path, false)) as any) out.push({ name, kind: h.kind }); return out; } catch { return []; } }
export const mediaPath = (sessionId: string, mediaId: string) => `sessions/${sessionId}/media/${mediaId}.f32`;
export function interleave(ch: Float32Array[]) { const n = ch[0]?.length ?? 0, c = ch.length, o = new Float32Array(n * c); for (let k = 0; k < c; k++) { const x = ch[k]; for (let i = 0; i < n; i++) o[i * c + k] = x[i]; } return o; }
/** reads frames [offset, offset+n) as separate channels, zero padded */
export async function readPCM(file: string, channels: number, offset: number, n: number): Promise<Float32Array[]> { const f = await readFile(file), out = Array.from({ length: channels }, () => new Float32Array(n)); if (!f) return out; const s = Math.max(0, offset), a = new Float32Array(await f.slice(s * channels * 4, (offset + n) * channels * 4).arrayBuffer()), m = Math.floor(a.length / channels), pad = s - offset; for (let k = 0; k < channels; k++) for (let i = 0; i < m && i + pad < n; i++) out[k][i + pad] = a[i * channels + k]; return out; }
