// Where feature modules plug their interface in.
import type { ComponentType } from 'react';
import { getUI, setUI } from '../model/store';
export interface PanelDef { id: string; title: string; component: ComponentType; dock: 'right' | 'bottom' | 'float'; /** float size */ w?: number; h?: number }
const panels = new Map<string, PanelDef>(); export const registerPanel = (...p: PanelDef[]) => p.forEach(x => panels.set(x.id, x)); export const panelDef = (id: string) => panels.get(id); export const allPanels = () => [...panels.values()];
export function openPanel(id: string) { const p = getUI().panels; setUI({ panels: [...p.filter(x => x !== id), id] }); } export const closePanel = (id: string) => setUI({ panels: getUI().panels.filter(x => x !== id) }); export const togglePanel = (id: string) => (getUI().panels.includes(id) ? closePanel(id) : openPanel(id)); export const panelOpen = (id: string) => getUI().panels.includes(id);
/** Named holes in the shell. 'edit' = edit window, 'mix' = mix window, 'transport' = extra transport controls, 'status' = status bar, 'overlay' = always mounted */
export type Slot = 'edit' | 'mix' | 'transport' | 'status' | 'overlay'; const slots = new Map<Slot, { order: number; c: ComponentType }[]>(); export function registerSlot(s: Slot, c: ComponentType, order = 0) { const a = slots.get(s) ?? []; a.push({ c, order }); a.sort((x, y) => x.order - y.order); slots.set(s, a); } export const slotItems = (s: Slot) => (slots.get(s) ?? []).map(x => x.c);
/** Custom interface for an effect, shown in its plugin window in place of the automatic one */
export type FxView = ComponentType<{ trackId: string; insertId: string }>; const views: { test: (fx: string) => boolean; c: FxView }[] = []; export const registerFxView = (test: (fx: string) => boolean, c: FxView) => void views.push({ test, c }); export const fxView = (fx: string) => views.find(v => v.test(fx))?.c;
/** Clip context-menu and track context-menu entries: list command ids */
export const clipMenu: string[] = [], trackMenu: string[] = [];
