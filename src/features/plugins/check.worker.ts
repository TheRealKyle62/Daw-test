// Runs a script once, on noise, in a locked-down worker that is thrown away afterwards.
import { compileScript } from '../../audio/scriptfx';
const post = postMessage.bind(globalThis);
onmessage = e => { const { code, sr } = e.data as { code: string; sr: number }; let err: string | null = null; const s = compileScript(code, sr, m => (err = m)); for (let i = 0; i < 8; i++) s.param(i, 0.5); let seed = 7; const rnd = () => ((seed = (seed * 16807) % 2147483647) / 2147483647) - 0.5; for (let k = 0; k < 400 && !err; k++) { const n = [128, 1, 37, 90][k % 4], L = new Float32Array(n), R = new Float32Array(n); for (let i = 0; i < n; i++) L[i] = R[i] = rnd(); if (k === 200) for (let i = 0; i < 8; i++) s.param(i, i % 2); s.process(L, R, null, null, n); } post(err); };
