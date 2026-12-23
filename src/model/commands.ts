// Command registry. Menus, shortcuts, the command search and scripts all go through here.
export interface Command { id: string; title: string; menu?: string; /** e.g. 'Mod+Shift+E', 'Space', 'Alt+ArrowLeft'. Mod = Ctrl or Cmd */ keys?: string[]; run: (arg?: any) => void | Promise<void>; when?: () => boolean; /** plain words for what to do first, shown when `when` says no */ why?: string | (() => string); /** other words people search for */ aliases?: string; checked?: () => boolean; hidden?: boolean }
const map = new Map<string, Command>(); const ls = new Set<() => void>(); let ver = 0;
const DEV = !!(import.meta as any).env?.DEV; const bump = () => { ver++; ls.forEach(f => f()); };
/** Ids are unique: a second command with the same id would silently replace the first */
export function registerCommand(...c: Command[]) { for (const x of c) { if (DEV && map.has(x.id)) console.error(`Two commands are called ${x.id}. Use replaceCommand if that is meant`); map.set(x.id, x); } bump(); }
/** For commands made from the user's own things, such as macros and window layouts */ export function replaceCommand(...c: Command[]) { for (const x of c) map.set(x.id, x); bump(); } export function removeCommand(id: string) { if (map.delete(id)) bump(); }
type Note = Pick<Command, 'why' | 'aliases'>; const notes = new Map<string, Note>(); /** Adds reasons and search words to commands registered elsewhere */ export function describeCommands(o: Record<string, Note>) { for (const id in o) notes.set(id, { ...notes.get(id), ...o[id] }); bump(); }
export const aliasesOf = (c: Command) => `${c.aliases ?? ''} ${notes.get(c.id)?.aliases ?? ''}`.trim();
/** Why a command can't run now, or null when it can */ export function whyNot(c: Command): string | null { if (!c.when || c.when()) return null; const w = c.why ?? notes.get(c.id)?.why; return (typeof w === 'function' ? w() : w) || `${c.title} isn't available right now`; }
export const commands = () => [...map.values()]; export const getCommand = (id: string) => map.get(id); export const commandsVersion = () => ver;
export const onCommands = (f: () => void) => (ls.add(f), () => void ls.delete(f));
/** Called for each command that runs, for macro recording */
export const runListeners = new Set<(id: string, arg?: unknown) => void>();
export async function runCommand(id: string, arg?: any) { const c = map.get(id); if (!c) throw new Error(`Unknown command ${id}`); const no = whyNot(c); if (no) { (await import('./store')).toast(no); return; } runListeners.forEach(f => f(id, arg)); try { await c.run(arg); } catch (e) { console.error(id, e); const { toast } = await import('./store'); toast(`${c.title} failed: ${(e as Error).message}`, 'error'); } }
let custom: Record<string, string[]> = {}; try { custom = JSON.parse(localStorage.getItem('daw.keys') || '{}'); } catch { /* storage unavailable */ }
export const keysFor = (c: Command) => custom[c.id] ?? c.keys ?? [];
export function setKeys(id: string, keys: string[] | null) { if (keys) custom[id] = keys; else delete custom[id]; try { localStorage.setItem('daw.keys', JSON.stringify(custom)); } catch { /* storage unavailable */ } ver++; ls.forEach(f => f()); }
export const isMac = typeof navigator !== 'undefined' && /Mac/.test(navigator.platform);
export function eventKey(e: KeyboardEvent) { const k = e.code.startsWith('Key') ? e.code.slice(3) : e.code.startsWith('Digit') ? e.code.slice(5) : e.code; return [(isMac ? e.metaKey : e.ctrlKey) && 'Mod', isMac && e.ctrlKey && 'Ctrl', e.altKey && 'Alt', e.shiftKey && 'Shift', k].filter(Boolean).join('+'); }
/** true when the focused control was reached with Tab, so Space and Enter belong to it. After a click they belong to the transport. */
let byKey = false; if (typeof document !== 'undefined') { addEventListener('pointerdown', () => { byKey = false; }, true); addEventListener('keydown', e => { if (e.key === 'Tab') byKey = true; }, true); }
const PRESS = 'button,a[href],summary,select,input,[role=button],[role=option],[role=tab],[role=menuitem],[role=slider]', MOVE = /^(Arrow|Home$|End$|Page)/, IN_TEXT = ['Mod+S', 'Mod+K'];
export function handleKey(e: KeyboardEvent): boolean {
  const el = e.target as HTMLElement | null, k = eventKey(e), plain = !e.ctrlKey && !e.metaKey && !e.altKey;
  if (el && (el.isContentEditable || /^(INPUT|TEXTAREA)$/.test(el.tagName)) && !(el as HTMLInputElement).matches('[type=range],[type=checkbox],[type=radio],[type=button],[type=color]') && !IN_TEXT.includes(k)) return false;
  if (el && plain && el.matches?.('select,[type=range],[type=radio],[role=slider]') && MOVE.test(e.key)) return false;
  if (el && plain && byKey && (el.matches?.('select') || /^(Space|Enter|NumpadEnter)$/.test(e.code)) && el.closest?.(PRESS)) return false;
  // Tab walks through a panel or window once you are in one. On the timeline it goes to the next transient.
  if (e.key === 'Tab' && plain && el?.closest?.('.float,.dock-r,.dock-b,.home')) return false;
  if (k === 'Mod+C' && getSelection()?.toString()) return false;
  let off: Command | null = null; for (const c of map.values()) if (keysFor(c).includes(k)) { if (c.when && !c.when()) { off ??= c; continue; } e.preventDefault(); void runCommand(c.id); return true; }
  if (off) { e.preventDefault(); if (!e.repeat) void runCommand(off.id); return true; } return false;
}
const NAMES: Record<string, string> = { ArrowLeft: '←', ArrowRight: '→', ArrowUp: '↑', ArrowDown: '↓', Comma: ',', Period: '.', Slash: '/', Backslash: '\\', Semicolon: ';', Quote: "'", BracketLeft: '[', BracketRight: ']', Minus: '-', Equal: '=', Backquote: '`', Escape: 'Esc', PageUp: 'Page Up', PageDown: 'Page Down', NumpadAdd: 'Keypad +', NumpadSubtract: 'Keypad -', NumpadMultiply: 'Keypad *', NumpadDivide: 'Keypad /', NumpadDecimal: 'Keypad .', NumpadEnter: 'Keypad Enter' };
export const prettyKey = (k: string) => k.split('+').map(p => p === 'Mod' ? (isMac ? '⌘' : 'Ctrl') : p === 'Alt' && isMac ? '⌥' : p === 'Shift' && isMac ? '⇧' : NAMES[p] ?? p.replace(/^Numpad(\d)$/, 'Keypad $1').replace(/^Digit/, '')).join('+');
