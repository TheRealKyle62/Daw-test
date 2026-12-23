import { expect, test, type Page } from '@playwright/test'; import { addCapture } from './live';
declare const daw: any; const SR = 48000;
/** A session with one 20 s tone clip; everything after this is done with the real mouse and keys */
async function start(page: Page) { const errs: string[] = []; page.on('pageerror', e => errs.push(e.message)); await page.goto('/'); await page.getByRole('button', { name: 'Create session' }).click(); await expect(page.getByTestId('timeline')).toBeVisible(); await page.evaluate(async () => { const n = 48000 * 20, x = new Float32Array(n).map((_, i) => 0.3 * Math.sin(i * 0.05)); const m = await daw.addMedia('tone', [x]); daw.edit('add', (s: any) => { const t = daw.makeTrack('audio', 'Tone', { channels: 1, pan: 0 }); t.playlists[0].clips.push(daw.makeClip({ mediaId: m.id, name: 'Tone', start: 0, length: n })); s.tracks.unshift(t); }); }); return errs; }
const head = (page: Page) => page.evaluate(() => daw.engine.playhead() as number);
/** samples per second the playhead covers, over about `ms` */
const speed = (page: Page, ms = 500) => page.evaluate(async ms => { const a = daw.engine.playhead(), t = performance.now(); await new Promise(r => setTimeout(r, ms)); return (daw.engine.playhead() - a) / 48000 / ((performance.now() - t) / 1000); }, ms);
const playing = (page: Page, v = true) => expect.poll(() => page.evaluate(() => daw.engine.isPlaying())).toBe(v);
/** drag across the bars ruler */
async function selectOnRuler(page: Page, a: number, b: number) { const r = (await page.getByTestId('rulers').boundingBox())!, X = await page.evaluate(([a, b]) => { const u = daw.getUI(); return [(a - u.scroll) / u.zoom, (b - u.scroll) / u.zoom]; }, [a, b]), y = r.y + 8; await page.mouse.move(r.x + X[0], y); await page.mouse.down(); await page.mouse.move(r.x + (X[0] + X[1]) / 2, y); await page.mouse.move(r.x + X[1], y, { steps: 3 }); await page.mouse.up(); }

test('J, K and L shuttle from any focus except text fields', async ({ page }) => {
  const errs = await start(page); await page.keyboard.press('l'); await playing(page); await page.waitForTimeout(300); expect(await speed(page)).toBeCloseTo(1, 0.7);
  await page.keyboard.press('l'); await page.waitForTimeout(300); const two = await speed(page); expect(two).toBeGreaterThan(1.7); expect(two).toBeLessThan(2.3); await page.keyboard.press('l'); await page.waitForTimeout(300); expect(await speed(page)).toBeGreaterThan(3.4);
  await page.keyboard.press('j'); await page.waitForTimeout(300); const back = await speed(page); expect(back).toBeLessThan(-0.8); expect(back).toBeGreaterThan(-1.2); await page.keyboard.press('k'); await playing(page, false); const at = await head(page); expect(at).toBeGreaterThan(SR); await page.waitForTimeout(200); expect(await head(page)).toBe(at);
  // two quick presses count twice, even while the first is still starting
  await page.keyboard.press('l'); await page.keyboard.press('l'); await playing(page); await page.waitForTimeout(300); expect(await speed(page)).toBeGreaterThan(1.7);
  // a drop-down list, an open menu, the piano roll and a dialog
  const grid = page.locator('label', { hasText: /^Grid/ }).locator('select').first(); await grid.focus(); const g = await grid.inputValue(); await page.keyboard.press('k'); await playing(page, false); expect(await grid.inputValue()).toBe(g);
  await page.keyboard.press('l'); await playing(page); await page.getByTitle(/^Playback speed/).or(page.locator('[data-tip^="Playback speed"]')).first().click(); await expect(page.getByRole('menuitemcheckbox').first()).toBeVisible(); await page.keyboard.press('k'); await playing(page, false); await page.keyboard.press('Escape');
  // text fields keep their letters
  await page.keyboard.press('Control+k'); await page.getByPlaceholder('Type what you want to do').fill(''); await page.keyboard.type('jkl'); await expect(page.getByPlaceholder('Type what you want to do')).toHaveValue('jkl'); await playing(page, false); await page.keyboard.press('Escape');
  // backwards from the start says why nothing happens, and reaching the start stops
  await page.keyboard.press('Enter'); await page.keyboard.press('j'); await expect(page.getByText("There's nothing before the start to play backwards")).toBeVisible(); await page.keyboard.press('l'); await playing(page); await page.waitForTimeout(500); await page.keyboard.press('j'); await playing(page); await playing(page, false); expect(errs).toEqual([]);
});

test('playing is shown only once it is true: no answer, cancel, blocked sound and retry', async ({ page }) => {
  const errs = await start(page); const btn = page.locator('[data-cmd="transport.play"]');
  // the audio thread never answers
  await page.evaluate(() => { const p = MessagePort.prototype as any, o = p.postMessage; (window as any).real = o; daw.engine.WAIT.ack = 600; p.postMessage = function (m: any, ...r: any[]) { if (m?.t === 'play') return; return o.call(this, m, ...r); }; });
  await btn.click(); await expect(page.locator('footer.status')).toContainText('Starting playback'); expect(await page.evaluate(() => daw.engine.isPlaying())).toBe(false); await expect(page.getByText(/Playback didn't start: the audio engine didn't answer/)).toBeVisible(); await expect(btn).toHaveAttribute('aria-label', 'Play');
  // stop calls it off
  await page.evaluate(() => { daw.engine.WAIT.ack = 5000; }); await btn.click(); await expect(btn).toHaveAttribute('aria-label', 'Stop'); await btn.click(); await expect(btn).toHaveAttribute('aria-label', 'Play'); await page.evaluate(() => { MessagePort.prototype.postMessage = (window as any).real; }); await page.waitForTimeout(400); await playing(page, false);
  // pressing play again works
  await btn.click(); await playing(page); await page.waitForTimeout(200); expect(await speed(page, 300)).toBeGreaterThan(0.7); await btn.click(); await playing(page, false);
  // the browser refuses sound
  await page.evaluate(async () => { daw.engine.WAIT.resume = 300; const c = daw.engine.audioContext(); await c.suspend(); (window as any).res = AudioContext.prototype.resume; AudioContext.prototype.resume = () => new Promise(() => {}); }); await btn.click(); await expect(page.getByText('Press play again to allow it')).toBeVisible(); await playing(page, false); await expect(page.locator('footer.status')).toContainText('Sound is paused by the browser');
  await page.evaluate(() => { AudioContext.prototype.resume = (window as any).res; }); await btn.click(); await playing(page); expect(errs).toEqual([]);
});

test('a failed start closes its audio context, and the next press starts afresh', async ({ page }) => {
  const errs = await start(page); await page.evaluate(() => { const A = (window as any).AudioContext, all: any[] = ((window as any).made = []); (window as any).AudioContext = class extends A { constructor(o: any) { super(o); all.push(this); } }; const m = AudioWorklet.prototype.addModule; let n = 0; AudioWorklet.prototype.addModule = function (...a: any) { return n++ ? m.apply(this, a) : Promise.reject(new Error('no network')); }; });
  await page.keyboard.press('Space'); await expect(page.getByText("Audio couldn't start: no network. Press play to try again")).toBeVisible(); await playing(page, false); await expect.poll(() => page.evaluate(() => (window as any).made.map((c: any) => c.state))).toEqual(['closed']); await page.keyboard.press('Space'); await playing(page); expect(await page.evaluate(() => (window as any).made.length)).toBe(2); expect(errs).toEqual([]);
});

test('the loop follows a new selection while playing, without a gap', async ({ page }) => {
  const errs = await start(page); await addCapture(page); await selectOnRuler(page, SR * 1, SR * 2); await page.keyboard.press('Control+Shift+L'); await page.keyboard.press('Space'); await playing(page); await page.waitForTimeout(1300); let p = await head(page); expect(p).toBeGreaterThan(SR * 0.95); expect(p).toBeLessThan(SR * 2.05);
  const g = await page.evaluate(() => daw.engine.stats().underruns); await selectOnRuler(page, SR * 4, SR * 5); await page.waitForTimeout(3600); const seen: number[] = []; for (let i = 0; i < 12; i++) { seen.push(await head(page)); await page.waitForTimeout(100); } expect(Math.min(...seen)).toBeGreaterThan(SR * 3.9); expect(Math.max(...seen)).toBeLessThan(SR * 5.1); expect(Math.max(...seen) - Math.min(...seen)).toBeGreaterThan(SR * 0.5);
  await selectOnRuler(page, SR * 0.5, SR * 1); await page.waitForTimeout(900); p = await head(page); expect(p).toBeGreaterThan(SR * 0.45); expect(p).toBeLessThan(SR * 1.05); await page.keyboard.press('Control+Shift+L'); await page.waitForTimeout(1200); expect(await head(page)).toBeGreaterThan(SR * 1.05); expect(await page.evaluate(() => daw.engine.stats().underruns)).toBe(g); await page.keyboard.press('Space'); await playing(page, false); expect(errs).toEqual([]);
});

test('sound carries on unbroken while the loop moves, and wraps where the new one says', async ({ page }) => {
  await start(page); await addCapture(page); const r = await page.evaluate(async () => { const w = window as any, n = 48000 * 20, ramp = new Float32Array(n).map((_, i) => i / n); const m = await daw.addMedia('ramp', [ramp]); daw.edit('x', (s: any) => { s.tracks[0].playlists[0].clips = [daw.makeClip({ mediaId: m.id, start: 0, length: n })]; }); daw.setUI({ loop: true, selStart: 48000, selEnd: 96000, selTracks: [] }); const { L } = await w.cap(48000, 3, async () => { await w.sleep(500); daw.setUI({ selStart: 60000, selEnd: 72000 }); }, { loop: undefined, record: false }); return { len: L.length }; });
  // recording holds the loop still on purpose, so the unbroken sound is measured on a tap of the output instead
  void r; const o = await page.evaluate(async () => { const w = window as any; await daw.engine.startAudio(); const c = daw.engine.audioContext() as AudioContext, url = URL.createObjectURL(new Blob(["registerProcessor('tap',class extends AudioWorkletProcessor{process(i){if(i[0][0])this.port.postMessage(i[0][0].slice());return true}})"], { type: 'text/javascript' })); await c.audioWorklet.addModule(url); const t = new AudioWorkletNode(c, 'tap'), got: Float32Array[] = []; t.port.onmessage = e => got.push(e.data); daw.engine.workletNode().connect(t, 0); daw.setUI({ loop: true, selStart: 48000, selEnd: 96000 }); await daw.engine.play({ from: 48000 }); await w.sleep(400); daw.setUI({ selStart: 60000, selEnd: 84000 }); await w.sleep(1800); daw.engine.stop(); const x = new Float32Array(got.length * 128); got.forEach((g, i) => x.set(g, i * 128)); const pos = Array.from(x, v => (v / Math.SQRT1_2) * 960000); let k = pos.findIndex(v => v > 40000); const jumps: number[][] = []; for (let i = k + 200; i < pos.length && pos[i] > 1000; i++) if (Math.abs(pos[i] - pos[i - 1] - 1) > 40) jumps.push([Math.round(pos[i - 1]), Math.round(pos[i])]); return { jumps, first: pos[k] }; });
  console.log(JSON.stringify(o)); expect(o.jumps.length).toBeGreaterThan(1); for (const [a, b] of o.jumps) { expect(Math.abs(a - o.jumps[0][0])).toBeLessThan(600); expect(Math.abs(b - o.jumps[0][1])).toBeLessThan(600); } expect(o.jumps[0][0] / o.jumps[0][1]).toBeCloseTo(84000 / 60000, 1);
});

test('opening the bounce window stops playback', async ({ page }) => { await start(page); await page.keyboard.press('Space'); await playing(page); await page.keyboard.press('Control+Alt+b'); await expect(page.getByRole('dialog')).toBeVisible(); await playing(page, false); });

test('listening to a take never changes the session', async ({ page }) => {
  await start(page); const btn = page.getByRole('button', { name: 'Listen' }); await page.evaluate(() => { daw.edit('take', (s: any) => { const t = s.tracks[0]; t.playlists.push({ id: 'p2', name: 'Take 2', clips: [] }); }); daw.setUI({ playlistView: { [daw.getSession().tracks[0].id]: true } }); }); const before = await page.evaluate(() => { (window as any).s0 = daw.getSession(); return daw.getSession().tracks[0].active; }); const lvl = () => page.evaluate(() => daw.engine.meterOf(daw.getSession().tracks[0].id)?.[0] ?? 0);
  await btn.click(); await playing(page); await expect(btn).toHaveAttribute('aria-pressed', 'true'); await page.waitForTimeout(500); expect(await lvl()).toBeLessThan(0.01); expect(await page.evaluate(() => daw.getSession() === (window as any).s0)).toBe(true); await btn.click(); await playing(page, false); await expect(btn).toHaveAttribute('aria-pressed', 'false'); await page.keyboard.press('Space'); await playing(page); await page.waitForTimeout(500); expect(await lvl()).toBeGreaterThan(0.1); expect(await page.evaluate(() => daw.getSession().tracks[0].active)).toBe(before);
});
