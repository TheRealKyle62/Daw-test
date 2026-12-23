import { expect, test } from '@playwright/test';
declare const daw: any;
// Needs the production build: npm run build && npx vite preview --port 5301, then PROD=1
test('installs, then opens and plays with no connection', async ({ page, context }) => {
  test.skip(!process.env.PROD, 'runs against the production build');
  await page.goto('/?sw'); await page.evaluate(async () => { await navigator.serviceWorker.ready; }); await page.waitForTimeout(2500); await page.reload(); await page.waitForFunction(() => !!navigator.serviceWorker.controller);
  await context.setOffline(true); await page.reload(); expect(await page.evaluate(() => crossOriginIsolated)).toBe(true); await page.getByRole('button', { name: 'Open demo session' }).click(); await expect.poll(() => page.evaluate(() => daw.getSession().tracks.length), { timeout: 30000 }).toBeGreaterThan(5);
  const p = await page.evaluate(async () => { await daw.engine.play({ from: 48000 * 20 }); await new Promise(r => setTimeout(r, 1200)); const m = daw.engine.meterOf(daw.getSession().tracks.find((t: any) => t.type === 'master').id)[0]; daw.engine.stop(); return m; }); expect(p).toBeGreaterThan(0.01);
});
