import { registerCommand } from '../../model/commands';
import { getSession, getUI, setUI } from '../../model/store';
import { registerPanel, togglePanel } from '../../ui/registry';
import { confirmBox } from '../../ui/controls';
import { RecordPanel, inputPeaks } from './Panel';
import * as rec from './recorder'; import * as dev from './device'; import * as cal from './calibrate';
registerPanel({ id: 'record', title: 'Recording', component: RecordPanel, dock: 'right' });
const mode = (id: rec.RecMode, title: string) => ({ id: `record.mode.${id}`, title, menu: 'Options', checked: () => rec.recMode() === id, when: () => !rec.isRecording(), run: async () => { if (id === 'destructive' && !(await confirmBox('Destructive recording', 'Punching in will permanently replace the audio inside existing clips and clear the undo history. Use it only when you are sure.', 'Turn on'))) return; setUI({ recMode: rec.recMode() === id ? 'normal' : id }); } });
registerCommand(
  { id: 'transport.record', title: 'Record', menu: 'Options', keys: ['F12', 'Mod+Space', 'Numpad3'], checked: () => rec.isRecording(), run: () => rec.record() },
  { id: 'record.capture', title: 'Capture audio already played', menu: 'Options', when: () => !rec.isRecording(), run: () => void rec.captureAudio() },
  { id: 'record.panel', title: 'Recording setup', menu: 'Setup', run: () => togglePanel('record') },
  mode('quick', 'QuickPunch'), mode('track', 'TrackPunch'), mode('destructive', 'Destructive recording'),
  { id: 'record.preroll', title: 'Pre-roll', menu: 'Options', keys: ['Mod+Shift+K'], checked: () => getUI().preRollOn, run: () => setUI({ preRollOn: !getUI().preRollOn }) },
  { id: 'record.postroll', title: 'Post-roll', menu: 'Options', checked: () => getUI().postRollOn, run: () => setUI({ postRollOn: !getUI().postRollOn }) },
  { id: 'record.disarm', title: 'Disarm all tracks', menu: 'Track', when: () => Object.values(getUI().armed).some(Boolean) && !rec.isRecording(), run: () => setUI({ armed: {} }) },
  { id: 'record.armSelected', title: 'Record-enable selected tracks', menu: 'Track', keys: ['Shift+R'], when: () => getUI().selTracks.length > 0 && !rec.isRecording(), run: () => { const u = getUI(), a = getSession().tracks.filter(t => u.selTracks.includes(t.id) && /audio|midi|instrument/.test(t.type)), on = a.some(t => !u.armed[t.id]); setUI({ armed: { ...u.armed, ...Object.fromEntries(a.map(t => [t.id, on])) } }); } },
);
setTimeout(() => { if ((window as any).daw) (window as any).daw.rec = { ...rec, ...dev, ...cal, inputPeaks, last: () => rec.lastRecording }; });
