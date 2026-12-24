// Where feature modules plug their interface in.
import type { ComponentType } from 'react';
import { getUI, setUI } from '../model/store';
import { raiseWin } from './windows';
export interface PanelDef { id: string; title: string; component: ComponentType; dock: 'right' | 'bottom' | 'float'; /** float size */ w?: number; h?: number; /** used together with the page behind it, so tapping there on a small screen doesn't close it */ keep?: boolean }
const panels = new Map<string, PanelDef>(); export const registerPanel = (...p: PanelDef[]) => p.forEach(x => panels.set(x.id, x)); export const panelDef = (id: string) => panels.get(id); export const allPanels = () => [...panels.values()];
export function openPanel(id: string) { const p = getUI().panels; const d = panels.get(id)?.dock; setUI({ panels: [...p.filter(x => x !== id), id], ...(d && d !== 'float' && { [`dock_${d}`]: id }) }); raiseWin(d === 'float' ? id : `dock_${d}`); } export const closePanel = (id: string) => setUI({ panels: getUI().panels.filter(x => x !== id) }); export const togglePanel = (id: string) => (getUI().panels.includes(id) ? closePanel(id) : openPanel(id)); export const panelOpen = (id: string) => getUI().panels.includes(id);
/** Named holes in the shell. 'edit' = edit window, 'mix' = mix window, 'transport' = extra transport controls, 'status' = status bar, 'overlay' = always mounted */
export type Slot = 'edit' | 'mix' | 'transport' | 'status' | 'overlay'; const slots = new Map<Slot, { order: number; c: ComponentType }[]>(); export function registerSlot(s: Slot, c: ComponentType, order = 0) { const a = slots.get(s) ?? []; a.push({ c, order }); a.sort((x, y) => x.order - y.order); slots.set(s, a); } export const slotItems = (s: Slot) => (slots.get(s) ?? []).map(x => x.c);
/** Custom interface for an effect, shown in its plugin window in place of the automatic one */
export type FxView = ComponentType<{ trackId: string; insertId: string }>; export { registerFxView, fxView } from '../features/mixer/fxviews';
/** Clip context-menu and track context-menu entries: list command ids */
export const clipMenu: string[] = [], trackMenu: string[] = [];
