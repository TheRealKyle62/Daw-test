// Effect and instrument descriptors. Feature modules add theirs with registerFx().
export interface ParamDef { name: string; min: number; max: number; def: number; unit?: string; /** knob curve */ curve?: 'lin' | 'log'; /** list of names makes it a menu; values are 0..n-1 */ options?: string[]; step?: number }
export interface FxDef { id: string; name: string; /** must match engine/registry.h */ type: number; category: 'EQ' | 'Dynamics' | 'Reverb' | 'Delay' | 'Modulation' | 'Saturation' | 'Pitch' | 'Utility' | 'Metering' | 'Instrument' | 'Restoration' | 'Other'; params: ParamDef[]; sidechain?: boolean; presets?: { name: string; params: number[] }[]; hidden?: boolean; keywords?: string }
const m = new Map<string, FxDef>();
export function registerFx(...d: FxDef[]) { for (const x of d) { if (x.params.length > 100) throw new Error(`${x.id}: at most 100 parameters`); m.set(x.id, x); } }
export const fxDef = (id: string) => m.get(id); export const allFx = () => [...m.values()].filter(f => !f.hidden); export const defaults = (id: string) => (m.get(id)?.params ?? []).map(p => p.def);
export function formatParam(p: ParamDef, v: number) { if (p.options) return p.options[Math.round(v)] ?? String(v); if (p.unit === 'Hz') return v >= 1000 ? `${(v / 1000).toFixed(v >= 10000 ? 1 : 2)} kHz` : `${v.toFixed(v < 100 ? 1 : 0)} Hz`; if (p.unit === 'dB') return v <= -144 ? '-∞ dB' : `${v > 0 ? '+' : ''}${v.toFixed(1)} dB`; if (p.unit === '%') return `${Math.round(v)}%`; return `${Math.abs(v) >= 100 ? v.toFixed(0) : v.toFixed(2)}${p.unit ? ' ' + p.unit : ''}`; }
registerFx(
  { id: 'trim', name: 'Trim', type: 1, category: 'Utility', params: [{ name: 'Gain', min: -48, max: 24, def: 0, unit: 'dB' }, { name: 'Invert L', min: 0, max: 1, def: 0, options: ['Off', 'On'] }, { name: 'Invert R', min: 0, max: 1, def: 0, options: ['Off', 'On'] }, { name: 'Swap L/R', min: 0, max: 1, def: 0, options: ['Off', 'On'] }, { name: 'Mono', min: 0, max: 1, def: 0, options: ['Off', 'On'] }] },
  { id: 'testdelay', name: 'Test Delay', type: 2, category: 'Utility', hidden: true, params: [{ name: 'Samples', min: 0, max: 8000, def: 0 }] },
);
