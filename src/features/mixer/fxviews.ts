// Custom plugin graphics. A view is drawn above the generic controls (or instead of them with { replace: true }).
// To change a parameter from a view use touch / move / release / setParam from '../automation' with key `fx.${insert.id}.${index}`,
// so automation, undo and groups work. Meter data: watchFx(insert.id) plus onEngine('viz').
import type { ComponentType } from 'react';
import type { Insert, Track } from '../../model/types';
export type FxViewProps = { track: Track; insert: Insert };
export interface FxViewOpts { replace?: boolean; /** keep the generic controls, folded away under the view */ fold?: boolean; w?: number }
/** The only list of plugin interfaces. Views get the insert itself and its ids, so either way of writing one works. ui/registry's registerFxView adds to it too. */
type Any = FxViewProps & { trackId: string; insertId: string }; interface View extends FxViewOpts { c: ComponentType<Any> } const views = new Map<string, View>(), tests: { test: (fx: string) => boolean; v: View }[] = [];
export function registerFxView(fx: string | ((fx: string) => boolean), c: ComponentType<Any>, o: FxViewOpts = {}) { const v = { ...o, c }; if (typeof fx === 'string') views.set(fx, v); else tests.push({ test: fx, v }); }
export const fxView = (id: string) => views.get(id) ?? tests.find(t => t.test(id))?.v;
