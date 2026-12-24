import { expose } from '../../model/debug';
import { registerCommand } from '../../model/commands';
import { clipsOf, type Clip } from '../../model/types';
import { getSession, getUI, onSession, setUI, toast } from '../../model/store';
import { clipMenu, openPanel, registerPanel } from '../../ui/registry';
import { registerClipPainter, repaintTimeline } from '../timeline/hooks';
import { isPlaying, playhead } from '../../audio/engine';
import { VideoPanel, popOut } from './Panel';
import { exportDialog, importWithDialog, offsetDialog, overlayDialog, pickFile, saveOverlay, speedDialog, task } from './dialogs';
import { extractFrom, findCuts, makeProxy, mismatch, place, probe, selectedVideo, setSpeed } from './import';
import { frameAt, hitAt, speedOf } from './frames';
import * as player from './player';
import * as view from './view';
import * as exp from './export';
registerPanel({ id: 'video', title: 'Video', component: VideoPanel, dock: 'float', keep: true, w: 520, h: 360 }, { id: 'video-docked', title: 'Video (docked)', component: VideoPanel, dock: 'right' });
try { const o = JSON.parse(localStorage.getItem('daw.video.overlay') || 'null'); if (o) setUI({ videoOverlay: o }); } catch { /* storage unavailable */ }
/** the selected video clip, or the one under the cursor, or the only one */
const target = (): Clip | null => { const s = getSession(); return selectedVideo() ?? hitAt(s, playhead())?.clip ?? s.tracks.filter(t => t.type === 'video').flatMap(clipsOf)[0] ?? null; }; const has = () => getSession().tracks.some(t => t.type === 'video' && clipsOf(t).length > 0); const need = () => { const c = target(); if (!c) throw new Error('select a video clip first'); return c; };
/** `arg` is a File, or { file, at, trackId, extract, pull, useRate }. Imports straight away, without the options window. */
async function importFile(arg: any) { const o = arg instanceof Blob ? { file: arg as File } : arg; if (!o?.file) return importPicked(); const p = await probe(o.file); const w = !o.pull && !o.useRate ? mismatch(p.fps, getSession()) : null; const r = await place(p, { at: o.at ?? (has() ? getUI().selStart : 0), ...o }); if (w) toast(w); openPanel(getUI().panels.includes('video-docked') ? 'video-docked' : 'video'); return r; }
async function importPicked() { const f = await pickFile(); if (f) await importWithDialog(f); }
registerCommand(
  { id: 'video.import', title: 'Import video', menu: 'File', run: importPicked },
  { id: 'video.importFile', title: 'Import video file', hidden: true, run: async a => { await importFile(a); } },
  { id: 'video.drop', title: 'Import dropped video', hidden: true, run: async a => { if (a instanceof Blob) await importWithDialog(a as File); else await importWithDialog(a.file, a.at, a.trackId); } },
  { id: 'video.export', title: 'Export video with the new mix', menu: 'File', when: has, run: exportDialog },
  { id: 'video.window', title: 'Video window', menu: 'Window', keys: ['Mod+Numpad9'], checked: () => getUI().panels.includes('video'), run: () => { const p = getUI().panels; setUI({ panels: p.includes('video') ? p.filter(x => x !== 'video') : [...p, 'video'] }); } },
  { id: 'video.popout', title: 'Video on a second monitor', menu: 'Window', run: popOut },
  { id: 'video.back', title: 'Back one video frame', menu: 'Options', keys: ['Mod+Alt+Comma'], run: () => void view.step(-1) },
  { id: 'video.forward', title: 'Forward one video frame', menu: 'Options', keys: ['Mod+Alt+Period'], run: () => void view.step(1) },
  { id: 'video.back10', title: 'Back ten video frames', menu: 'Options', keys: ['Alt+Shift+Comma'], run: () => void view.step(-10) },
  { id: 'video.forward10', title: 'Forward ten video frames', menu: 'Options', keys: ['Alt+Shift+Period'], run: () => void view.step(10) },
  { id: 'video.timecode', title: 'Timecode over the picture', menu: 'View', checked: () => view.overlayOpts().tc, run: () => saveOverlay({ ...view.overlayOpts(), tc: !view.overlayOpts().tc }) },
  { id: 'video.overlay', title: 'Timecode overlay settings', menu: 'Setup', run: overlayDialog },
  { id: 'video.offset', title: 'Video sync offset', menu: 'Setup', run: () => offsetDialog(window) },
  { id: 'video.trackView', title: 'Video track shows pictures', menu: 'View', checked: () => getUI().videoTrackView !== 'block', run: () => setUI({ videoTrackView: getUI().videoTrackView === 'block' ? 'frames' : 'block' }) },
  { id: 'video.extract', title: 'Extract sound from video', menu: 'Clip', when: has, run: async () => { const c = need(); await task('Extracting sound', p => extractFrom(c, p), false); } },
  { id: 'video.speed', title: 'Video pull-up and pull-down', menu: 'Clip', when: has, run: () => speedDialog(need()) },
  { id: 'video.proxy', title: 'Make a lighter copy of the video', menu: 'Clip', when: has, run: async () => { const m = getSession().media[need().mediaId!]; const r = await task('Making a lighter copy', async (p, s) => { await makeProxy(m, p, s); return true; }); if (r) { setUI({ videoProxy: true }); toast('Playing the lighter copy. Exports still use the original'); } } },
  { id: 'video.cuts', title: 'Find picture cuts and add markers', menu: 'Clip', when: has, run: async () => { const c = need(); const r = await task('Finding cuts', (p, s) => findCuts(c, p, s)); if (r) toast(r.length ? `Added ${r.length} markers` : 'No cuts found'); } },
);
clipMenu.push('video.extract', 'video.cuts', 'video.proxy', 'video.speed');
let tm = 0; const repaint = () => { if (!tm) tm = window.setTimeout(() => { tm = 0; repaintTimeline(); }, 80); }; player.onThumb(repaint);
registerClipPainter('video', (g, c, b) => { const s = b.session, y = b.y, h = b.h, spp = b.zoom, x = (c.start - b.scroll) / spp, w = c.length / spp, v0 = b.x0, v1 = b.x1, m = c.mediaId ? s.media[c.mediaId] : null; if (!m?.video || h < 12) return; g.save(); g.beginPath(); g.rect(Math.max(x, v0), y, Math.min(x + w, v1) - Math.max(x, v0), h); g.clip(); if (getUI().videoTrackView !== 'block') { const e = player.entry(m); if (e.idx) { const tw = Math.max(16, (h * m.video.width) / m.video.height), k = speedOf(m) / s.sampleRate, per = tw * spp * k * m.video.fps; let q = 1; while (q * 2 < per) q *= 2; const lp = c.loopLen && c.loopLen < c.length ? c.loopLen : 0; for (let i = Math.max(0, Math.floor((v0 - x) / tw)); x + i * tw < Math.min(x + w, v1); i++) { const r = i * tw * spp, f = Math.floor(frameAt(e.idx.ts, (c.offset + (lp ? r % lp : r)) * k) / q) * q, t = player.thumb(m.file, f); if (t) g.drawImage(t, x + i * tw, y, tw, h); g.fillStyle = 'rgba(0,0,0,.5)'; g.fillRect(x + (i + 1) * tw - 1, y, 1, h); } } else if (e.state === 'bad') { g.fillStyle = '#fff'; g.font = '12px sans-serif'; g.fillText(e.msg ?? "This video can't be read", Math.max(x, v0) + 6, y + h / 2); } } g.restore(); });
// index videos as soon as a session opens so the first frame is quick
let seen: unknown = null; onSession(() => { const m = getSession().media; if (m === seen) return; seen = m; for (const x of Object.values(m)) if (x.kind === 'video') void player.ready(x).then(repaint, repaint); });
expose('dawVideo', { ...player, ...view, ...exp, importFile, findCuts, makeProxy, setSpeed, mismatch, target, isPlaying });
