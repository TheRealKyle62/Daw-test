import { defineConfig } from 'vite';
import react from '@vitejs/plugin-react';
import { fileURLToPath } from 'node:url';
const headers = { 'Cross-Origin-Opener-Policy': 'same-origin', 'Cross-Origin-Embedder-Policy': 'require-corp', 'Cross-Origin-Resource-Policy': 'same-origin' };
export default defineConfig({
  plugins: [react()],
  resolve: { alias: { '@': fileURLToPath(new URL('./src', import.meta.url)) } },
  cacheDir: process.env.PORT ? `node_modules/.vite-${process.env.PORT}` : undefined, server: { headers, ...(process.env.PORT ? { hmr: false } : {}) }, preview: { headers },
  worker: { format: 'es' }, build: { target: 'esnext', chunkSizeWarningLimit: 3000 },
  test: { include: ['tests/unit/**/*.test.ts'], testTimeout: 60000 },
} as any);
