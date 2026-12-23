import { registerCommand } from '../../model/commands';
import { getUI, toast } from '../../model/store';
import { clipMenu, openPanel, registerPanel } from '../../ui/registry';
import { AdrPanel, CueTable, addCue, printBeeps } from './cues';
import { compareDialog, conformDialog } from './conform';
import { LibraryPanel, LoudnessPanel, StemsPanel, alignDialogue, fillRoomTone, matchChannels } from './panels';
registerPanel({ id: 'adr', title: 'ADR', component: AdrPanel, dock: 'bottom' }, { id: 'foley', title: 'Foley cues', component: () => <CueTable list="foley" />, dock: 'bottom' }, { id: 'spotting', title: 'Spotting notes', component: () => <CueTable list="spotting" />, dock: 'bottom' }, { id: 'loudness', title: 'Loudness report', component: LoudnessPanel, dock: 'bottom' }, { id: 'stems', title: 'Stems', component: StemsPanel, dock: 'bottom' }, { id: 'library', title: 'Sound library', component: LibraryPanel, dock: 'right' });
const clip = () => getUI().selClips.length > 0;
registerCommand(
  { id: 'post.adrCue', title: 'Add ADR cue from selection', menu: 'Event', run: () => { addCue('adr'); openPanel('adr'); } }, { id: 'post.foleyCue', title: 'Add Foley cue from selection', menu: 'Event', run: () => { addCue('foley'); openPanel('foley'); } }, { id: 'post.spot', title: 'Add spotting note here', menu: 'Event', run: () => { addCue('spotting'); openPanel('spotting'); } },
  { id: 'post.beeps', title: 'Print ADR beeps to a track', menu: 'Event', run: printBeeps }, { id: 'post.conform', title: 'Conform to a new cut', menu: 'Event', run: conformDialog }, { id: 'post.compare', title: 'Conform by comparing videos', menu: 'Event', run: compareDialog },
  { id: 'post.roomTone', title: 'Fill room tone from clip', menu: 'Clip', when: clip, run: async (a?: { seconds?: number }) => { await fillRoomTone(a?.seconds); } }, { id: 'post.matchChannels', title: 'Expand to field recorder channels', menu: 'Clip', when: clip, run: () => { matchChannels(); } }, { id: 'post.align', title: 'Align replacement dialogue', menu: 'Clip', when: () => getUI().selClips.length === 2, run: async () => { toast(await alignDialogue()); } });
clipMenu.push('post.roomTone', 'post.matchChannels', 'post.align');
