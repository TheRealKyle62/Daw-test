// Command registry. Menus, shortcuts, the command search and scripts all go through here.
export interface Command { id: string; title: string; menu?: string; /** e.g. 'Mod+Shift+E', 'Space', 'Alt+ArrowLeft'. Mod = Ctrl or Cmd */ keys?: string[]; run: (arg?: any) => void | Promise<void>; when?: () => boolean; checked?: () => boolean; hidden?: boolean }
const map = new Map<string, Command>(); const ls = new Set<() => void>(); let ver = 0;
export function registerCommand(...c: Command[]) { for (const x of c) map.set(x.id, x); ver++; ls.forEach(f => f()); }
export const commands = () => [...map.values()]; export const getCommand = (id: string) => map.get(id); export const commandsVersion = () => ver;
export const onCommands = (f: () => void) => (ls.add(f), () => void ls.delete(f));
/** Called for each command that runs, for macro recording */
export const runListeners = new Set<(id: string, arg?: unknown) => void>();
export async function runCommand(id: string, arg?: any) { const c = map.get(id); if (!c) throw new Error(`Unknown command ${id}`); if (c.when && !c.when()) return; runListeners.forEach(f => f(id, arg)); try { await c.run(arg); } catch (e) { console.error(id, e); const { toast } = await import('./store'); toast(`${c.title} failed: ${(e as Error).message}`, 'error'); } }
let custom: Record<string, string[]> = {}; try { custom = JSON.parse(localStorage.getItem('daw.keys') || '{}'); } catch { /* storage unavailable */ }
export const keysFor = (c: Command) => custom[c.id] ?? c.keys ?? [];
export function setKeys(id: string, keys: string[] | null) { if (keys) custom[id] = keys; else delete custom[id]; try { localStorage.setItem('daw.keys', JSON.stringify(custom)); } catch { /* storage unavailable */ } ver++; ls.forEach(f => f()); }
export const isMac = typeof navigator !== 'undefined' && /Mac/.test(navigator.platform);
export function eventKey(e: KeyboardEvent) { const k = e.code.startsWith('Key') ? e.code.slice(3) : e.code.startsWith('Digit') ? e.code.slice(5) : e.code; return [(isMac ? e.metaKey : e.ctrlKey) && 'Mod', isMac && e.ctrlKey && 'Ctrl', e.altKey && 'Alt', e.shiftKey && 'Shift', k].filter(Boolean).join('+'); }
export function handleKey(e: KeyboardEvent): boolean {
  const el = e.target as HTMLElement | null; if (el && (el.isContentEditable || /^(INPUT|TEXTAREA|SELECT)$/.test(el.tagName)) && !(el as HTMLInputElement).matches('[type=range],[type=checkbox],[type=button]')) return false;
  const k = eventKey(e); for (const c of map.values()) if (keysFor(c).includes(k) && (!c.when || c.when())) { e.preventDefault(); void runCommand(c.id); return true; } return false;
}
export const prettyKey = (k: string) => k.replace('Mod', isMac ? '⌘' : 'Ctrl').replace('ArrowLeft', '←').replace('ArrowRight', '→').replace('ArrowUp', '↑').replace('ArrowDown', '↓').replace('Alt', isMac ? '⌥' : 'Alt').replace('Shift', isMac ? '⇧' : 'Shift');
