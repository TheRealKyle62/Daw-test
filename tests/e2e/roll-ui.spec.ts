import { expect, test, type Page } from '@playwright/test';
declare const daw: any;
// The piano roll with real mouse and keys only. Notes: a 1 beat at 60, b 1 beat at 64, c a sixteenth at 67.
async function start(page: Page) { const errs: string[] = []; page.on('pageerror', e => errs.push(e.message)); await page.goto('/'); await page.getByRole('button', { name: 'Create session' }).click(); await expect(page.getByTestId('timeline')).toBeVisible(); await page.evaluate(() => { daw.edit('setup', (s: any) => { const mk = (n: string, notes: any[]) => { const k = daw.makeTrack('instrument', n, { height: 84 }); k.inserts[0] = { id: `i${n}`, fx: 'synth', params: daw.fx.defaults('synth'), bypass: false }; k.playlists[0].clips.push(daw.makeClip({ id: `clip${n}`, kind: 'midi', name: n, start: 0, length: 192000, notes, cc: [] })); return k; }; s.tracks.unshift(mk('Keys', [{ id: 'a', t: 0, d: 960, p: 60, v: 100 }, { id: 'b', t: 1920, d: 960, p: 64, v: 80 }, { id: 'c', t: 2880, d: 240, p: 67, v: 60 }]), mk('Bass', [{ id: 'z', t: 0, d: 480, p: 40, v: 90 }])); }); daw.setUI({ size_bottom: 430 }); }); const c = (await page.getByTestId('timeline').boundingBox())!, h = (await page.locator('[data-track]').first().boundingBox())!; await page.mouse.dblclick(c.x + 100, h.y + h.height * 0.7); await expect(page.getByTestId('piano-grid')).toBeVisible(); await page.waitForTimeout(200); return errs; }
/** where a tick and pitch are, from the roll's own view */
const pt = async (page: Page, t: number, p: number) => { const b = (await page.getByTestId('piano-grid').boundingBox())!, { x, y } = await page.evaluate(([t, p]) => daw.midi.rollPoint(t, p), [t, p]); return { x: b.x + x, y: b.y + y }; };
const drag = async (page: Page, a: { x: number; y: number }, b: { x: number; y: number }) => { await page.mouse.move(a.x, a.y); await page.mouse.down(); await page.mouse.move((a.x + b.x) / 2, (a.y + b.y) / 2, { steps: 3 }); await page.mouse.move(b.x, b.y, { steps: 3 }); await page.mouse.up(); };
const note = (page: Page, id: string) => page.evaluate(id => { const n = daw.getSession().tracks[0].playlists[0].clips[0].notes.find((n: any) => n.id === id); return n && [n.t, n.d, n.p, n.v]; }, id);
const sel = (page: Page) => page.evaluate(() => [...(daw.getUI().midiSel ?? [])].sort());
const midRow = pt;

test('marquee, count, resize, shorten and quantise', async ({ page }) => {
  const errs = await start(page), roll = page.getByTestId('piano-roll'); await roll.getByRole('button', { name: 'Select', exact: true }).click(); const a = await pt(page, 1700, 69), b = await pt(page, 3600, 62); await drag(page, a, b); expect(await sel(page)).toEqual(['b', 'c']); await expect(roll.getByText('2 selected')).toBeVisible();
  // deleting and undoing keeps the count honest
  await page.keyboard.press('Delete'); await expect(roll.getByText('1 notes')).toBeVisible(); await page.getByTestId('piano-grid').focus(); await page.keyboard.press('Control+z'); expect(await note(page, 'b')).toEqual([1920, 960, 64, 80]);
  // the right edge resizes and leaves the start alone, taken just inside or just outside
  let e = await midRow(page, 960, 60); await drag(page, { x: e.x - 3, y: e.y }, { x: (await pt(page, 1440, 60)).x, y: e.y }); expect((await note(page, 'a'))!.slice(0, 3)).toEqual([0, 1440, 60]); e = await midRow(page, 1440, 60); await drag(page, { x: e.x + 3, y: e.y }, { x: (await pt(page, 960, 60)).x, y: e.y }); expect((await note(page, 'a'))!.slice(0, 3)).toEqual([0, 960, 60]);
  // a one-step note gets shorter without Alt
  e = await midRow(page, 3120, 67); await drag(page, { x: e.x - 2, y: e.y }, { x: (await pt(page, 3000, 67)).x, y: e.y }); const c = (await note(page, 'c'))!; expect(c[0]).toBe(2880); expect(c[1]).toBeLessThan(200); expect(c[1]).toBeGreaterThan(0);
  await roll.getByRole('button', { name: 'Quantise', exact: true }).click(); await expect(page.getByText(/Already on the grid|Quantised:/)).toBeVisible(); expect(errs).toEqual([]);
});

test('velocity: drag one note while another is selected', async ({ page }) => {
  await start(page); const p = await midRow(page, 400, 60); await page.mouse.click(p.x, p.y); expect(await sel(page)).toEqual(['a']); const l = (await page.getByTestId('piano-lane').boundingBox())!, x = (await pt(page, 1920, 60)).x + 1; await drag(page, { x, y: l.y + l.height * 0.4 }, { x, y: l.y + l.height - 6 }); expect((await note(page, 'b'))![3]).toBeLessThan(15); expect((await note(page, 'a'))![3]).toBe(100); const xa = (await pt(page, 0, 60)).x + 1; await drag(page, { x: xa, y: l.y + l.height * 0.5 }, { x: xa, y: l.y + 4 }); expect((await note(page, 'a'))![3]).toBeGreaterThan(120);
});

test('arrows with nothing selected stay in the roll, another MIDI track takes it over, J K L work inside', async ({ page }) => {
  const errs = await start(page); await page.getByTestId('piano-grid').focus(); await page.keyboard.press('Escape'); await page.keyboard.press('Control+x'); await expect(page.getByText('Select some notes to cut first')).toBeVisible(); await page.keyboard.press('ArrowUp'); await expect(page.getByTestId('piano-grid')).toBeVisible(); expect(await sel(page)).toEqual(['a']); await page.keyboard.press('ArrowUp'); expect((await note(page, 'a'))![2]).toBe(61);
  await page.keyboard.press('l'); await expect.poll(() => page.evaluate(() => daw.engine.isPlaying())).toBe(true); await page.keyboard.press('k'); await expect.poll(() => page.evaluate(() => daw.engine.isPlaying())).toBe(false);
  await page.locator('[data-track]').nth(1).getByText('Bass', { exact: true }).click(); await expect(page.getByTestId('piano-roll')).toContainText('Bass: Bass'); await page.getByTestId('piano-roll').getByRole('button', { name: 'Fit', exact: true }).click(); await page.waitForTimeout(100); const y = await pt(page, 0, 40), g = (await page.getByTestId('piano-grid').boundingBox())!; expect(y.y).toBeGreaterThan(g.y); expect(y.y).toBeLessThan(g.y + g.height); expect(errs).toEqual([]);
});
