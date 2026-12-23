import { expect, test } from '@playwright/test';
declare const daw: any;
test('plays, streams, meters, loops, renders and survives reload', async ({ page }) => {
  const errs: string[] = []; page.on('pageerror', e => errs.push(e.message)); page.on('console', m => m.type() === 'error' && errs.push(m.text()));
  await page.goto('/'); await page.getByRole('button', { name: 'Create session' }).click(); await expect(page.getByTestId('edit-window')).toBeVisible();
  const r = await page.evaluate(async () => {
    const n = 48000 * 4, x = new Float32Array(n).map((_, i) => 0.5 * Math.sin((i * 2 * Math.PI * 440) / 48000)); const m = await daw.addMedia('tone', [x, x]); const t = daw.makeTrack('audio', 'Tone'); t.playlists[0].clips.push(daw.makeClip({ mediaId: m.id, start: 0, length: n })); daw.edit('add', (s: any) => { s.tracks.unshift(t); });
    await daw.engine.play({ from: 0 }); const w = (ms: number) => new Promise(r => setTimeout(r, ms)); await w(700); const a = daw.engine.playhead(); await w(500); const b = daw.engine.playhead(), mt = daw.engine.meterOf(t.id)?.[0], st = daw.engine.stats(); const at = daw.engine.stop();
    daw.setUI({ loop: true, selStart: 24000, selEnd: 36000 }); await daw.engine.play({ from: 24000 }); await w(900); const lp = daw.engine.playhead(); daw.engine.stop();
    const [o] = await daw.engine.renderOffline({ start: 0, end: n }); let d = 0; for (let i = 100; i < n - 100; i++) d = Math.max(d, Math.abs(o[0][i] - x[i])); await daw.saveSession(); return { rate: (b - a) / 48000, mt, st, at, lp, d, id: daw.getSession().id };
  });
  console.log(JSON.stringify(r)); expect(r.rate).toBeGreaterThan(0.4); expect(r.rate).toBeLessThan(0.62); expect(r.mt).toBeCloseTo(0.5, 1); expect(r.st.underruns).toBe(0); expect(r.lp).toBeGreaterThanOrEqual(24000); expect(r.lp).toBeLessThan(36000); expect(r.d).toBeLessThan(1e-6);
  await page.reload(); await page.getByRole('button', { name: 'Untitled', exact: true }).click(); await expect(page.getByTestId('edit-window')).toBeVisible(); expect(await page.evaluate(() => daw.getSession().tracks.length)).toBe(2); await page.screenshot({ path: 'test-results/core.png' }); expect(errs).toEqual([]);
});

test('64 stereo tracks stream without dropouts', async ({ page }) => {
  await page.goto('/'); await page.getByRole('button', { name: 'Create session' }).click(); await expect(page.getByTestId('edit-window')).toBeVisible();
  const secs = Number(process.env.STRESS ?? 8);
  const st = await page.evaluate(async secs => { const n = 48000 * 30, x = new Float32Array(n).map(() => (Math.random() - 0.5) * 0.02), ms: any[] = []; for (let i = 0; i < 16; i++) ms.push(await daw.addMedia('n' + i, [x, x])); daw.edit('add', (s: any) => { for (let i = 0; i < 64; i++) { const t = daw.makeTrack('audio', 'T' + i); for (let k = 0; k * 30 < secs + 30; k++) t.playlists[0].clips.push(daw.makeClip({ mediaId: ms[(i + k) % 16].id, start: k * n, length: n })); s.tracks.unshift(t); } }); await daw.engine.play({ from: 0 }); await new Promise(r => setTimeout(r, secs * 1000)); const s = daw.engine.stats(), p = daw.engine.playhead(); daw.engine.stop(); return { ...s, p: p / 48000 }; }, secs);
  console.log(JSON.stringify(st)); expect(st.underruns).toBe(0); expect(st.p).toBeGreaterThan(secs * 0.8);
});

test('no shortcut is claimed by two commands', async ({ page }) => {
  await page.goto('/'); const d = await page.evaluate(() => { const m: Record<string, string[]> = {}; for (const c of daw.commands()) for (const k of daw.keysFor(c)) (m[k] ??= []).push(c.id); return Object.entries(m).filter(x => x[1].length > 1).map(x => x.join(': ')); }); expect(d).toEqual([]);
});
