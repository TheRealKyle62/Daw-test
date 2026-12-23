// File, undo and transport commands that everything else assumes exist.
import { registerCommand } from '../../model/commands';
import { getSession, getUI, history, onSession, redo, setUI, toast, undo } from '../../model/store';
import * as eng from '../../audio/engine';
import { listSessions, releaseSession, saveSession } from '../../storage/session';
import { ask } from '../../ui/controls';
import { edit } from '../../model/store';
import { palette } from '../../ui/App';
import { describe } from './words';
import { setScrollY } from '../timeline/view';
import { bbtToTick, sampleToTick, tickToBBT, tickToSample } from '../../model/time';
// A session opens stopped, at the start, scrolled to the top
let cur = getSession().id; onSession(() => { const id = getSession().id; if (id === cur) return; cur = id; if (eng.isPlaying()) eng.stop(); eng.locate(0); setScrollY(0); });
const jump = (d: number) => { const s = getSession(), b = tickToBBT(s, sampleToTick(s, eng.playhead()) + (d < 0 ? -1 : 1)); eng.locate(tickToSample(s, bbtToTick(s, Math.max(0, b.bar + (d > 0 ? 1 : 0))))); };
registerCommand(
  { id: 'app.palette', title: 'Search commands', menu: 'Help', keys: ['Mod+K'], run: palette },
  { id: 'file.save', title: 'Save', menu: 'File', keys: ['Mod+S'], run: async () => { await saveSession(true); toast('Saved'); } },
  { id: 'file.rename', title: 'Rename session', menu: 'File', run: async () => { const n = await ask('Rename session', 'Name', getSession().name); if (!n?.trim()) return; edit('Rename session', s => { s.name = n.trim(); }); const id = getSession().id; if ((await listSessions()).some(x => x.id !== id && x.name.toLowerCase() === n.trim().toLowerCase())) toast(`Another session is also called ${n.trim()}. Both are kept, told apart by date`); } },
  { id: 'file.close', title: 'Close session', menu: 'File', run: async () => { eng.stop(); await saveSession(); eng.shutdown(); releaseSession(); cur = ''; try { localStorage.removeItem('daw.last'); } catch { /* storage unavailable */ } setUI({ home: true, panels: [] }); } },
  { id: 'edit.undo', title: 'Undo', menu: 'Edit', keys: ['Mod+Z'], when: () => history().past.length > 0, run: undo },
  { id: 'edit.redo', title: 'Redo', menu: 'Edit', keys: ['Mod+Shift+Z', 'Mod+Y'], when: () => history().future.length > 0, run: redo },
  { id: 'transport.play', title: 'Play or stop', menu: 'Options', keys: ['Space', 'Numpad0'], run: () => eng.toggle() },
  { id: 'transport.zero', title: 'Return to start', menu: 'Options', keys: ['Enter', 'NumpadEnter', 'Home'], run: () => { eng.locate(0); setUI({ selStart: 0, selEnd: 0, scroll: 0 }); } },
  { id: 'transport.rewind', title: 'Back one bar', menu: 'Options', keys: ['Numpad1'], run: () => jump(-1) },
  { id: 'transport.forward', title: 'Forward one bar', menu: 'Options', keys: ['Numpad2'], run: () => jump(1) },
  { id: 'transport.loop', title: 'Loop playback', menu: 'Options', keys: ['Mod+Shift+L', 'Numpad4'], checked: () => getUI().loop, run: () => setUI({ loop: !getUI().loop }) },
  { id: 'transport.click', title: 'Click track', menu: 'Options', keys: ['Numpad7'], checked: () => getUI().click, run: () => setUI({ click: !getUI().click }) },
  { id: 'view.theme', title: 'Light theme', menu: 'View', checked: () => getUI().theme === 'light', run: () => setUI({ theme: getUI().theme === 'light' ? 'dark' : 'light' }) },
  { id: 'view.toggle', title: 'Switch between Edit and Mix', menu: 'Window', keys: ['Mod+Equal'], run: () => setUI({ view: getUI().view === 'mix' ? 'edit' : 'mix' }) },
);
queueMicrotask(describe);
