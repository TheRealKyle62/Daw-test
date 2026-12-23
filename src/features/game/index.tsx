import { registerCommand } from '../../model/commands';
import { getUI, toast } from '../../model/store';
import { clipMenu, openPanel, registerPanel } from '../../ui/registry';
import { GamePanel, exportGame, makeVariations, placeLoop, showTab } from './panels';
registerPanel({ id: 'game', title: 'Game audio', component: GamePanel, dock: 'bottom' });
const sel = () => getUI().selClips.length > 0; const show = (t: string) => () => { showTab(t); openPanel('game'); };
registerCommand(
  { id: 'game.export', title: 'Export game assets', menu: 'File', keys: ['Mod+Alt+Shift+G'], run: show('export') }, { id: 'game.exportNow', title: 'Export game assets with last settings', menu: 'File', run: async () => { await exportGame(); } },
  { id: 'game.variations', title: 'Make variations', menu: 'Clip', when: sel, run: async (a?: any) => { if (a) { const { name, ...o } = a; await makeVariations({ seed: 1, count: 8, pitch: 2, level: 2, timing: 15, layerChance: 1, ...o }, name ?? 'Variation'); } else show('var')(); } },
  { id: 'game.loop', title: 'Make seamless loop', menu: 'Clip', when: sel, run: async (a?: any) => { if (a) { const r = await placeLoop({ ms: 500, shape: 'auto', ...a }, a.repeats ?? 4); toast(r.seam < 1.5 ? 'Loop made' : 'Loop made, but the join may click'); } else show('loop')(); } },
  { id: 'game.container', title: 'Preview as random container', menu: 'Clip', when: sel, run: show('cont') }, { id: 'game.layers', title: 'Preview layer blend', menu: 'Clip', when: sel, run: show('layer') }, { id: 'game.match', title: 'Match clip loudness', menu: 'Clip', when: sel, run: show('match') });
clipMenu.push('game.variations', 'game.loop', 'game.container', 'game.match');
