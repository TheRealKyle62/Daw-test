import { getCommand, keysFor, prettyKey, runCommand, whyNot } from '../../model/commands';
import { getSession, getUI, trackOf } from '../../model/store';
import type { MenuItem } from '../../ui/controls';
import { trackMenu } from '../../ui/registry';
import { moveToFolder } from './ops';
/** Right-click menu for a track, shared by the mix window, the track list and the edit window */
export function trackMenuItems(id: string): MenuItem[] { const s = getSession(), o: MenuItem[] = []; for (const c of trackMenu) { if (c === '-') { o.push({ sep: true }); continue; } const x = getCommand(c); if (x) o.push({ label: x.title, checked: x.checked?.(), disabled: whyNot(x) != null, why: whyNot(x) ?? undefined, keys: keysFor(x)[0] && prettyKey(keysFor(x)[0]), run: () => void runCommand(c) }); } const f = s.tracks.filter(t => t.type === 'folder' && t.id !== id), sel = getUI().selTracks.includes(id) ? getUI().selTracks : [id]; if (f.length || trackOf(s, id)?.parent) o.push({ sep: true }, { head: 'Folder' }, ...f.map(t => ({ label: t.name, checked: trackOf(s, id)?.parent === t.id, run: () => moveToFolder(sel, t.id) })), { label: 'Not in a folder', checked: !trackOf(s, id)?.parent, run: () => moveToFolder(sel, null) }); return o; }
