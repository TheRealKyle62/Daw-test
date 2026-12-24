// Safari before version 26 has no createWritable(). It can only write through access handles, and only inside a worker.
// This adds createWritable() to browsers without it, so the rest of the app doesn't have to know.
type Cmd = { op: 'open'; keep: boolean } | { op: 'write'; at: number; data: ArrayBuffer } | { op: 'cut'; size: number } | { op: 'close' };
interface Access { read(b: any, o?: any): number; write(b: any, o?: any): number; truncate(n: number): void; flush(): void; getSize(): number; close(): void }
const inWorker = typeof document === 'undefined';
/** One open file, inside a worker */
export function fileOps(get: () => Promise<any>) { let h: Access | null = null; return async (c: Cmd) => {
  if (c.op === 'open') { h = await (await get()).createSyncAccessHandle(); if (!c.keep) h!.truncate(0); return h!.getSize(); }
  if (!h) throw new Error('This file is not open');
  if (c.op === 'write') { const n = h.write(new Uint8Array(c.data), { at: c.at }); if (n < c.data.byteLength) throw new DOMException('There is no space left', 'QuotaExceededError'); } else if (c.op === 'cut') h.truncate(c.size); else { try { h.flush(); } finally { h.close(); h = null; } }
  return 0; }; }
let worker: Worker | null = null, id = 0; const wait = new Map<number, { ok: (v: number) => void; no: (e: Error) => void }>();
function remote(path: string[]) { const file = ++id; if (!worker) { worker = new Worker(new URL('./writable.worker.ts', import.meta.url), { type: 'module' }); worker.onmessage = e => { const { n, v, err, name } = e.data, w = wait.get(n); wait.delete(n); if (err) w?.no(new DOMException(err, name)); else w?.ok(v); }; worker.onerror = e => { for (const w of wait.values()) w.no(new Error(e.message || 'The file writer stopped')); wait.clear(); worker = null; }; }
  return (c: Cmd) => new Promise<number>((ok, no) => { const n = ++id; wait.set(n, { ok, no }); worker!.postMessage({ n, file, path, c }, c.op === 'write' ? [c.data] : []); }); }
const copy = (d: any): ArrayBuffer => (d instanceof ArrayBuffer ? d.slice(0) : new Uint8Array(new Uint8Array(d.buffer, d.byteOffset, d.byteLength)).buffer);
async function createWritable(this: any, o?: { keepExistingData?: boolean }) { const run = inWorker ? fileOps(async () => this) : remote((await (await navigator.storage.getDirectory()).resolve(this)) ?? (() => { throw new Error('This file is outside the browser’s own storage'); })());
  await run({ op: 'open', keep: !!o?.keepExistingData }); let at = 0;
  const put = async (d: any) => { if (d && typeof d === 'object' && 'type' in d && typeof d.type === 'string' && !(d instanceof Blob)) { if (d.type === 'truncate') { await run({ op: 'cut', size: d.size }); at = Math.min(at, d.size); return; } if (d.position != null) at = d.position; if (d.type === 'seek') return; d = d.data; }
    if (typeof d === 'string') d = new TextEncoder().encode(d); if (d instanceof Blob) { for (let i = 0; i < d.size; i += 4 << 20) { const b = await d.slice(i, i + (4 << 20)).arrayBuffer(), n = b.byteLength; await run({ op: 'write', at, data: b }); at += n; } return; } const b = copy(d), n = b.byteLength; await run({ op: 'write', at, data: b }); at += n; };
  const shut = async () => { await run({ op: 'close' }); }; const s = new WritableStream<any>({ write: put, close: shut, abort: shut }) as any, close = s.close.bind(s);
  s.write = (d: any) => { const w = s.getWriter(), p = w.write(d); w.releaseLock(); return p; }; s.seek = (position: number) => s.write({ type: 'seek', position }); s.truncate = (size: number) => s.write({ type: 'truncate', size }); s.close = () => close(); return s; }
/** Returns true when the browser needed it */
export function addWritable(P: any = (globalThis as any).FileSystemFileHandle?.prototype) { if (!P || 'createWritable' in P) return false; P.createWritable = createWritable; return true; }
addWritable();
