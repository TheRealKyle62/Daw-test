// One stack for everything that sits above the page: docked panels on small screens, floating windows, dialogs and menus.
// The order in the stack decides what covers what and what Escape closes, so depth never grows beyond the bands below.
import { useEffect, useId, useLayoutEffect, useRef, useSyncExternalStore } from 'react';
export type WinKind = 'dock' | 'float' | 'modal' | 'menu'; interface Win { id: string; kind: WinKind; close: () => void }
const RANK: Record<WinKind, number> = { dock: 0, float: 1, modal: 2, menu: 3 }, BASE: Record<WinKind, [number, number]> = { dock: [300, 90], float: [500, 390], modal: [900, 90], menu: [1000, 90] };
let st: Win[] = [], ver = 0; const ls = new Set<() => void>(); const on = (f: () => void) => (ls.add(f), () => void ls.delete(f));
/** The page and lower dialogs can't be clicked or reached with Tab while a dialog is open */
function settle() { ver++; if (typeof document !== 'undefined') { const m = st.filter(w => w.kind === 'modal'), top = m[m.length - 1]?.id, root = document.getElementById('root'); if (root) root.inert = m.length > 0; document.querySelectorAll<HTMLElement>('.modal-bg').forEach(e => { e.inert = e.dataset.win !== top; }); } ls.forEach(f => f()); }
/** where to put focus back when the top dialog goes: the control last used in the dialog below, or on the page */
let held = false; if (typeof document !== 'undefined') { addEventListener('keydown', e => { held = e.code === 'Space' || /Enter$/.test(e.code); }, true); for (const n of ['keyup', 'blur', 'pointerdown']) addEventListener(n, () => { held = false; }, true); }
let pageFocus: HTMLElement | null = null; const lastIn = new WeakMap<Element, HTMLElement>(); if (typeof document !== 'undefined') addEventListener('focusin', e => { const m = (e.target as HTMLElement).closest?.('.modal-bg'); if (m) lastIn.set(m, e.target as HTMLElement); }, true);
const giveBack = () => { const w = [...st].reverse().find(x => x.kind === 'modal'), m = w && document.querySelector(`.modal-bg[data-win="${CSS.escape(w.id)}"]`), to = m ? lastIn.get(m) : pageFocus; if (!m) pageFocus = null; if (!to || to === document.body) return; const go = () => { const a = document.activeElement; if (to.isConnected && (!a || a === document.body || !a.isConnected || a.closest('.modal-bg'))) to.focus({ preventScroll: true }); };
  // The Enter that closed a dialog must not also press the button that gets focus back
  if (held && to.matches('button,a,[role=button]')) addEventListener('keyup', () => setTimeout(go), { once: true, capture: true }); else go(); };
export function pushWin(w: Win): () => void { if (w.kind === 'modal' && !modalOpen()) pageFocus = document.activeElement as HTMLElement; st = [...st.filter(x => x.id !== w.id), w].sort((a, b) => RANK[a.kind] - RANK[b.kind]); settle(); return () => { if (st.includes(w)) { st = st.filter(x => x !== w); settle(); if (w.kind === 'modal') giveBack(); } }; }
export function raiseWin(id: string) { const i = st.findIndex(w => w.id === id); if (i < 0 || !st.slice(i + 1).some(w => w.kind === st[i].kind)) return; const w = st[i]; st = [...st.filter(x => x !== w), w].sort((a, b) => RANK[a.kind] - RANK[b.kind]); settle(); }
export const wins = () => st.map(w => ({ id: w.id, kind: w.kind })); export const topWin = (): Win | undefined => st[st.length - 1]; export const modalOpen = () => st.some(w => w.kind === 'modal');
export function zOf(id: string) { const w = st.find(x => x.id === id); if (!w) return undefined; const [b, n] = BASE[w.kind]; return b + Math.min(n, st.filter(x => x.kind === w.kind).indexOf(w)); }
/** Puts a component on the stack while it is mounted (and `open`). Returns its id and depth. */
export function useWin(kind: WinKind, close: () => void, id?: string, open = true) { const own = useId(), key = id ?? own, c = useRef(close); c.current = close; useLayoutEffect(() => (open ? pushWin({ id: key, kind, close: () => c.current() }) : undefined), [key, kind, open]); useSyncExternalStore(on, () => ver); return { id: key, z: zOf(key) }; }
let pressed = false; if (typeof addEventListener !== 'undefined') { addEventListener('pointerdown', () => { pressed = true; }, true); for (const n of ['pointerup', 'pointercancel', 'blur']) addEventListener(n, () => { pressed = false; }, true); }
const typing = (e: Element | null) => !!e?.matches?.('input:not([type=range]):not([type=checkbox]):not([type=radio]):not([type=button]),textarea,[contenteditable=true]');
/** Escape: leaves a text box that isn't part of the top window, or closes the top window. True if it did something. Escape in the middle of a drag belongs to the drag. */
export function escape(e: KeyboardEvent): boolean { if (pressed) return false; const el = e.target as HTMLElement | null, w = topWin(); if (el?.matches?.('input[type=search]') && (el as HTMLInputElement).value) return false; if (typing(el) && !(w && el!.closest(`[data-win="${CSS.escape(w.id)}"]`))) { el!.blur(); return true; } if (!w) return false; w.close(); return true; }
/** Re-renders when the window changes size */
export function useSize() { const s = useSyncExternalStore(f => { addEventListener('resize', f); return () => removeEventListener('resize', f); }, () => `${innerWidth}x${innerHeight}`); const [w, h] = s.split('x').map(Number); return { w, h }; }
/** Below this the right and bottom panels cover the page and the menus sit behind one button */
export const SMALL = 768; export const useSmall = () => useSize().w <= SMALL;
/** For windows that don't block the page: if focus was inside when it closed, it goes back to where it came from */
export function useFocusBack() { const was = useRef<HTMLElement | null>(null); useLayoutEffect(() => { was.current = document.activeElement as HTMLElement; }, []); useEffect(() => () => { const p = was.current; if (p?.isConnected && document.activeElement === document.body) p.focus({ preventScroll: true }); }, []); }
