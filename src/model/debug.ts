// Console and test access. Off for visitors, so a page script or pasted snippet has nothing to grab.
// On in development, with ?debug in the address, or after localStorage.setItem('daw.debug', '1').
const on = (() => { if (import.meta.env?.DEV) return true; try { return new URLSearchParams(location.search).has('debug') || localStorage.getItem('daw.debug') === '1'; } catch { return false; } })();
export const debugging = on; export function expose(name: string, api: object) { if (on) (globalThis as any)[name] = api; }
/** Adds to one shared console object */
export function exposeMore(name: string, ...api: object[]) { if (on) Object.assign((globalThis as any)[name] ??= {}, ...api); }
