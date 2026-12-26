// Whether to use the phone layout. A phone is a touch screen whose shorter side is no wider than a hand; tablets keep the full layout.
import { useSyncExternalStore } from 'react';
export type Layout = 'auto' | 'phone' | 'desktop'; const KEY = 'daw.layout', page = typeof window !== 'undefined' && typeof document !== 'undefined' && typeof matchMedia === 'function';
let pref: Layout = 'auto'; if (page) try { const v = localStorage.getItem(KEY); if (v === 'phone' || v === 'desktop') pref = v; } catch { /* storage unavailable */ }
/** '' = not a phone. The screen is measured, not the window, so the on-screen keyboard can't change the answer */
export type Phone = '' | 'up' | 'side'; const work = (): Phone => { if (!page || pref === 'desktop') return ''; const touch = navigator.maxTouchPoints > 0 || matchMedia('(pointer:coarse)').matches; if (pref !== 'phone' && !(touch && Math.min(screen.width, screen.height) <= 540)) return ''; return innerWidth > 540 && innerWidth > innerHeight ? 'side' : 'up'; };
let now: Phone = ''; const ls = new Set<() => void>(); const look = () => { const n = work(); if (n === now) return; now = n; if (n) document.documentElement.dataset.phone = n; else delete document.documentElement.dataset.phone; ls.forEach(f => f()); };
// before every other resize listener, so they all see the new answer
if (page) { look(); addEventListener('resize', look, true); }
export const phone = () => now; export const isPhone = () => now !== ''; export const usePhone = () => useSyncExternalStore(f => (ls.add(f), () => void ls.delete(f)), () => now);
export const layout = () => pref; export function setLayout(l: Layout) { pref = l; try { if (l === 'auto') localStorage.removeItem(KEY); else localStorage.setItem(KEY, l); } catch { /* storage unavailable */ } dispatchEvent(new Event('resize')); }
