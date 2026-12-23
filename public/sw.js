// Makes the app work offline after the first visit. Responses keep the isolation headers the audio engine needs.
// The build writes its own version here, so every release changes this file and browsers notice it.
const VERSION = '__VERSION__', PREFIX = 'daw-', CACHE = PREFIX + VERSION;
const HEAD = { 'Cross-Origin-Opener-Policy': 'same-origin', 'Cross-Origin-Embedder-Policy': 'require-corp', 'Cross-Origin-Resource-Policy': 'same-origin' };
const isolate = r => { if (!r || r.type === 'opaque' || r.status === 0) return r; const h = new Headers(r.headers); for (const k in HEAD) h.set(k, HEAD[k]); return new Response(r.body, { status: r.status, statusText: r.statusText, headers: h }); };
self.addEventListener('install', e => e.waitUntil((async () => { const l = await (await fetch('/assets.json', { cache: 'no-store' })).json(); const c = await caches.open(CACHE); await Promise.all(l.files.map(async f => { const r = await fetch(f, { cache: 'reload' }); if (!r.ok) throw new Error(`${f}: ${r.status}`); await c.put(f, r); })); })()));
// The new version waits until the person agrees to reload or every tab is closed. Pages open on the old one keep their own files.
self.addEventListener('message', e => { if (e.data === 'use-new-version') self.skipWaiting(); });
self.addEventListener('activate', e => e.waitUntil((async () => { for (const k of await caches.keys()) if (k.startsWith(PREFIX) && k !== CACHE) await caches.delete(k); await self.clients.claim(); })()));
// Files under /assets/ carry a hash in their name and never change, so the stored copy is always right. Anything else asks the network first.
self.addEventListener('fetch', e => { const u = new URL(e.request.url); if (e.request.method !== 'GET' || u.origin !== location.origin || u.pathname === '/assets.json') return; const nav = e.request.mode === 'navigate', key = nav ? '/' : u.pathname;
  e.respondWith((async () => { const c = await caches.open(CACHE); if (u.pathname.startsWith('/assets/')) return isolate((await c.match(key)) ?? (await fetch(e.request))); try { const r = await fetch(e.request); if (r.ok || !(await c.match(key))) return isolate(r); } catch (x) { if (!(await c.match(key))) throw x; } return isolate(await c.match(key)); })()); });
