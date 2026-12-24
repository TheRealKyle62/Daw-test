// Writes files for the page in browsers where only a worker can. See writable.ts.
import { fileOps } from './writable';
const open = new Map<number, ReturnType<typeof fileOps>>(), last = new Map<number, Promise<unknown>>();
const find = async (p: string[]) => { let d: any = await navigator.storage.getDirectory(); for (const x of p.slice(0, -1)) d = await d.getDirectoryHandle(x); return d.getFileHandle(p[p.length - 1], { create: true }); };
onmessage = e => { const { n, file, path, c } = e.data; const f = open.get(file) ?? fileOps(() => find(path)); open.set(file, f); const run = async () => { try { postMessage({ n, v: await f(c) }); } catch (x) { postMessage({ n, err: (x as Error).message || 'The file could not be written', name: (x as Error).name }); } if (c.op === 'close') { open.delete(file); last.delete(file); } }; last.set(file, (last.get(file) ?? Promise.resolve()).then(run)); };
