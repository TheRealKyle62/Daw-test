import { expect, type Page } from '@playwright/test';
declare const daw: any;
/** The demo session, opened from Home the way a person would */
export async function demo(page: Page) { await page.goto('/'); await page.getByRole('button', { name: /open demo session/i }).first().click(); await expect(page.getByTestId('edit-window')).toBeVisible({ timeout: 60000 }); await expect.poll(() => page.evaluate(() => daw.getSession().tracks.length), { timeout: 60000 }).toBeGreaterThan(7); }
/** Menu bar, then item */
export async function menu(page: Page, m: string, item: string | RegExp) { await page.getByRole('button', { name: m, exact: true }).first().click(); await page.getByRole('menuitem', { name: item }).first().click(); }
export const fresh = async (page: Page) => { await page.goto('/'); await page.getByRole('button', { name: 'Create session' }).click(); await expect(page.getByTestId('edit-window')).toBeVisible(); };
/** One track with a sine on it, `peak` high */
export const tone = (page: Page, peak: number, name = 'Tone', sec = 2) => page.evaluate(async ({ peak, name, sec }) => { const n = 48000 * sec, x = new Float32Array(n).map((_, i) => peak * Math.sin((i * 2 * Math.PI * 997) / 48000)), m = await daw.addMedia(name, [x, x]), t = daw.makeTrack('audio', name, { channels: 2 }); t.playlists[0].clips.push(daw.makeClip({ mediaId: m.id, name, start: 0, length: n })); daw.edit('tone', (s: any) => { s.tracks.unshift(t); }); return { track: t.id, clip: t.playlists[0].clips[0].id }; }, { peak, name, sec });
export const SIZE = /, (\d+ bytes|\d+ KB|\d+\.\d MB)/;
