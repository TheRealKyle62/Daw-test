// Custom plugin graphics. A view is drawn above the generic controls (or instead of them with { replace: true }).
// To change a parameter from a view use touch / move / release / setParam from '../automation' with key `fx.${insert.id}.${index}`,
// so automation, undo and groups work. Meter data: watchFx(insert.id) plus onEngine('viz').
import type { ComponentType } from 'react';
import type { Insert, Track } from '../../model/types';
export type FxViewProps = { track: Track; insert: Insert };
const views = new Map<string, { c: ComponentType<FxViewProps>; replace: boolean; w?: number }>();
export function registerFxView(fxId: string, c: ComponentType<FxViewProps>, o: { replace?: boolean; w?: number } = {}) { views.set(fxId, { c, replace: !!o.replace, w: o.w }); }
export const fxView = (id: string) => views.get(id);
