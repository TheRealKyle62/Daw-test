import './defs'; import './loader';
import { registerCommand } from '../../model/commands';
import { openPanel, registerPanel, trackMenu } from '../../ui/registry';
import { InstrumentPanel } from './Panel';
import { PresetBrowser, loadPreset } from './PresetBrowser'; import * as presets from './presets';
import { Launcher } from './Launcher'; import * as launch from './launch';
registerPanel({ id: 'instrument', title: 'Instrument', component: InstrumentPanel, dock: 'right' }, { id: 'launcher', title: 'Clip launcher', component: Launcher, dock: 'bottom' }, { id: 'presets', title: 'Presets', component: PresetBrowser, dock: 'right' });
registerCommand({ id: 'instrument.show', title: 'Instrument and sounds', menu: 'Track', run: () => openPanel('instrument') }); trackMenu.push('instrument.show', 'presets.show');

registerCommand({ id: 'presets.show', title: 'Preset browser', menu: 'View', run: () => openPanel('presets') }, { id: 'launcher.show', title: 'Clip launcher', menu: 'View', run: () => openPanel('launcher') }, { id: 'launcher.stop', title: 'Stop all launched clips', menu: 'Options', when: () => launch.live().size > 0, run: launch.stopAll }, { id: 'launcher.back', title: 'Return launched tracks to the timeline', menu: 'Options', when: () => launch.live().size > 0, run: () => launch.toTimeline() });
setTimeout(() => { const d = (window as any).daw; if (d) { d.launch = launch; d.presets = { ...presets, loadPreset }; } });
