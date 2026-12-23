import { defineConfig } from 'vite';
import react from '@vitejs/plugin-react';
import { createHash } from 'node:crypto';
import { readFileSync, readdirSync, writeFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
const headers = { 'Cross-Origin-Opener-Policy': 'same-origin', 'Cross-Origin-Embedder-Policy': 'require-corp', 'Cross-Origin-Resource-Policy': 'same-origin' };
/** Lists every built file so the service worker can store them all on first visit */
const offlineList = () => { let out = 'dist'; return { name: 'offline-list', apply: 'build' as const, configResolved(c: any) { out = c.build.outDir; }, closeBundle() { const files: string[] = [], walk = (d: string) => { for (const f of readdirSync(d, { withFileTypes: true })) { const p = `${d}/${f.name}`; if (f.isDirectory()) walk(p); else if (!/sw\.js$|assets\.json$|\.map$/.test(f.name)) files.push(p.slice(out.length)); } }; walk(out); const h = createHash('sha1'); files.sort().forEach(f => h.update(f).update(readFileSync(out + f))); { const v = h.copy().digest('hex').slice(0, 10), sw = `${out}/sw.js`; /* the browser only looks for an update when this file changes */ writeFileSync(sw, readFileSync(sw, 'utf8').replace('__VERSION__', v)); } writeFileSync(`${out}/assets.json`, JSON.stringify({ version: h.digest('hex').slice(0, 10), files: ['/', ...files.filter(f => f !== '/index.html')] })); } }; };
export default defineConfig({
  plugins: [react(), offlineList()],
  resolve: { alias: { '@': fileURLToPath(new URL('./src', import.meta.url)) } },
  cacheDir: process.env.PORT ? `node_modules/.vite-${process.env.PORT}` : undefined, server: { headers, ...(process.env.PORT ? { hmr: false } : {}) }, preview: { headers },
  // Found up front, or the dev server can load two copies of Mediabunny and lose its registered encoders
  optimizeDeps: { include: ['mediabunny', '@mediabunny/mp3-encoder', '@mediabunny/flac-encoder', '@mediabunny/aac-encoder', '@mediabunny/prores'] },
  worker: { format: 'es' }, build: { target: 'esnext', chunkSizeWarningLimit: 3000 },
  test: { include: ['tests/unit/**/*.test.ts'], testTimeout: 60000 },
} as any);
