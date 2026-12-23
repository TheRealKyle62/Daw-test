import './defs'; import './loader';
import { registerCommand } from '../../model/commands';
import { openPanel, registerPanel, trackMenu } from '../../ui/registry';
import { InstrumentPanel } from './Panel';
registerPanel({ id: 'instrument', title: 'Instrument', component: InstrumentPanel, dock: 'right' });
registerCommand({ id: 'instrument.show', title: 'Instrument and sounds', menu: 'Track', run: () => openPanel('instrument') }); trackMenu.push('instrument.show');
