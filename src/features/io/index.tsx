import { registerCommand } from '../../model/commands';
import { getSession, getUI, toast } from '../../model/store';
import { registerPanel } from '../../ui/registry';
import { openPanel, togglePanel } from '../../ui/registry';
import { BouncePanel, showBounce, sources, stemSources } from './BounceDialog';
import { StoragePanel, backupsDialog, importDataDialog, pickFiles, relinkDialog, saveAsDialog, setupDialog } from './dialogs';
import { aafExportDialog, aafImport } from './aafdialogs'; import * as aaf from './aafsession';
import { deliver, deliverText, sizeText } from './deliver'; import * as bounce from './bounce'; import * as ex from './exchange'; import * as loud from './loudness'; import * as wav from './wav'; import * as zip from './zip';
registerPanel({ id: 'bounce', title: 'Bounces', component: BouncePanel, dock: 'right' }, { id: 'storage', title: 'Storage', component: StoragePanel, dock: 'right' });
const picker = () => 'showDirectoryPicker' in window, dl = (t: string, n: string) => deliverText(n, t);
registerCommand(
  { id: 'file.saveAs', title: 'Save as', menu: 'File', keys: ['Mod+Shift+S'], run: () => saveAsDialog(true) },
  { id: 'file.saveCopy', title: 'Save a copy', menu: 'File', run: () => saveAsDialog(false) },
  { id: 'file.backups', title: 'Go back to a backup', menu: 'File', run: backupsDialog },
  { id: 'file.bounce', title: 'Bounce mix', menu: 'File', keys: ['Mod+Alt+B'], run: () => showBounce() },
  { id: 'file.bounceTracks', title: 'Export tracks as files', menu: 'File', run: () => { const sel = getUI().selTracks, a = sources().filter(x => x.kind === 'strip' && (sel.length ? sel.includes(x.id) : getSession().tracks.find(t => t.id === x.id)?.type !== 'aux')); showBounce({ sources: a, start: 0, end: bounce.sessionEnd(getSession()), name: '{number} {source}' }, 'Export tracks'); } },
  { id: 'file.stems', title: 'Export stems', menu: 'File', run: () => { const s = getSession(); showBounce({ sources: stemSources(s), start: 0, end: bounce.sessionEnd(s) }, 'Export stems'); } },
  { id: 'file.archive', title: 'Save an archive to disk', menu: 'File', run: async () => { toast('Packing the session'); const { file, missing } = await ex.archiveFile(); deliver(file, file.name, missing.length ? `${missing.length} missing ${missing.length === 1 ? 'file' : 'files'} couldn't be included` : '', missing.length > 0); } },
  { id: 'file.restore', title: 'Open an archive', menu: 'File', run: async () => { const [f] = await pickFiles('.daw,.zip'); if (f) { const lost: string[] = []; await ex.restoreArchive(f, true, lost); if (lost.length) toast(`Opened ${f.name}, but ${lost.length} ${lost.length === 1 ? 'file is' : 'files are'} missing from it: ${lost.slice(0, 3).join(', ')}${lost.length > 3 ? ' and more' : ''}. Clips using ${lost.length === 1 ? 'it' : 'them'} are silent`, 'error'); else toast(`Opened ${f.name}, ${sizeText(f.size)}`); } } },
  { id: 'file.saveFolder', title: 'Save to a folder', menu: 'File', when: picker, run: async () => { let d; try { d = await (window as any).showDirectoryPicker({ mode: 'readwrite' }); } catch { return; } toast('Writing files'); const m = await ex.saveFolder(d); toast(m.length ? `Saved, but ${m.length} files were missing` : 'Session saved to that folder', m.length ? 'error' : 'info'); } },
  { id: 'file.openFolder', title: 'Open from a folder', menu: 'File', when: picker, run: async () => { let d; try { d = await (window as any).showDirectoryPicker(); } catch { return; } await ex.openFolder(d); } },
  { id: 'file.importSession', title: 'Import tracks from another session', menu: 'File', keys: ['Mod+Alt+Shift+I'], run: importDataDialog },
  { id: 'file.importEdl', title: 'Import an EDL', menu: 'File', run: async () => { const [f] = await pickFiles('.edl,.txt'); if (!f) return; const r = ex.applyEDL(await f.text(), f.name.replace(/\.[^.]+$/, '')); toast(`${r.clips} edits placed as clips, ${r.markers} as markers`); } },
  { id: 'file.importAaf', title: 'Import an AAF', menu: 'File', run: (f?: File) => aafImport(f instanceof File ? f : undefined) },
  { id: 'file.exportAaf', title: 'Export as AAF', menu: 'File', run: aafExportDialog },
  { id: 'file.importDawproject', title: 'Import a DAWproject', menu: 'File', run: async () => { const [f] = await pickFiles('.dawproject'); if (!f) return; const r = await ex.importDawproject(f); toast(`Added ${r.tracks} tracks.${r.notes.length ? ` ${r.notes.join('. ')}.` : ''}`); } },
  { id: 'file.exportDawproject', title: 'Export as DAWproject', menu: 'File', run: async () => { const r = await ex.dawprojectFile(); deliver(r.file, r.file.name, r.notes.slice(0, 3).join('. ')); } },
  { id: 'file.report', title: 'Export session info as text', menu: 'File', run: () => dl(ex.sessionReport(), `${bounce.safeName(getSession().name)} info.txt`) },
  { id: 'file.relink', title: 'Find missing files', menu: 'File', run: relinkDialog },
  { id: 'setup.session', title: 'Session setup', menu: 'Setup', run: setupDialog },
  { id: 'setup.storage', title: 'Storage', menu: 'Setup', run: () => togglePanel('storage') },
  { id: 'window.bounces', title: 'Show bounces', menu: 'File', hidden: true, run: () => openPanel('bounce') },
);
setTimeout(() => { if ((window as any).daw) (window as any).daw.io = { ...bounce, ...ex, ...loud, wav, zip, aaf }; });
