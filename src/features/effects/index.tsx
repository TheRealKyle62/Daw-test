import { effectDefs, TEMPO } from './defs';
import { registerCommand } from '../../model/commands';
import { edit, getSession, toast } from '../../model/store';
import { uid } from '../../model/factory';
import { defaults, fxDef } from '../../fx/registry';
import { registerFxView } from '../mixer/fxviews';
import { openFx } from '../mixer/open';
import { DynEqView, EqView, MatchView, MbView } from './eqviews';
import { ConvView, DopplerView, DynView, irMaker, LoudView, PhaseView, RefView, SpectrumView, TunerView } from './views';
import { TempoGrid } from './parts';
import './samples';
for (const d of effectDefs) if (d.params.some(p => p.name === TEMPO)) registerFxView(d.id, TempoGrid, { replace: true, w: 560 });
for (const id of ['comp', 'limiter', 'gate', 'deess', 'buscomp', 'transient']) registerFxView(id, DynView, { w: 560 });
registerFxView('eq', EqView, { replace: true, w: 640 }); registerFxView('lineq', EqView, { replace: true, w: 640 }); registerFxView('dyneq', DynEqView, { replace: true, w: 640 }); registerFxView('eqmatch', MatchView, { replace: true, w: 640 }); registerFxView('multiband', MbView, { replace: true, w: 720 });
registerFxView('convolution', ConvView, { replace: true, w: 540 }); registerFxView('reference', RefView, { replace: true, w: 440 }); registerFxView('loudness', LoudView, { replace: true, w: 560 }); registerFxView('spectrum', SpectrumView, { w: 640 }); registerFxView('phase', PhaseView, { replace: true, w: 330 }); registerFxView('tuner', TunerView, { w: 340 }); registerFxView('doppler', DopplerView, { w: 540 });
/** Puts a meter on the master, or opens the one already there */
function masterMeter(fx: string) { const s = getSession(), t = s.tracks.find(x => x.type === 'master'); if (!t) { toast('Add a master fader first'); return; } const have = t.inserts.find(x => x?.fx === fx); if (have) { openFx(t.id, have.id); return; } let n = t.inserts.lastIndexOf(null); if (n < 0) { toast('The master has no free insert'); return; } const id = uid(); edit(`Add ${fxDef(fx)!.name}`, d => { d.tracks.find(x => x.id === t.id)!.inserts[n] = { id, fx, params: defaults(fx), bypass: false }; }); openFx(t.id, id); }
registerCommand(
  { id: 'fx.loudness', title: 'Loudness meter on the master', menu: 'Window', run: () => masterMeter('loudness') },
  { id: 'fx.spectrum', title: 'Spectrum on the master', menu: 'Window', run: () => masterMeter('spectrum') },
  { id: 'fx.phase', title: 'Phase scope on the master', menu: 'Window', run: () => masterMeter('phase') },
  { id: 'fx.irmaker', title: 'Record a space for convolution reverb', menu: 'Setup', run: () => irMaker() },
);
// Each file in views/ registers its own plugin windows, replacing the ones above
import.meta.glob('./views/*.tsx', { eager: true });
