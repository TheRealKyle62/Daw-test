// iPhones never send a "context menu" event, so holding a slot, a fader or a counter did nothing there. This sends one after half a second of holding still.
// The timeline and track headers have their own hold.
const OWN = '.hd,[data-testid=timeline],input,select,textarea,.ph-roll,.knob';
export function holdForMenu() { let t: ReturnType<typeof setTimeout> | undefined, x = 0, y = 0, id = -1, fired = false; const off = () => clearTimeout(t);
  addEventListener('pointerdown', e => { off(); fired = false; if (e.pointerType !== 'touch' || !e.isPrimary) return; const el = e.target as Element; if (el.closest(OWN)) return; x = e.clientX; y = e.clientY; id = e.pointerId; t = setTimeout(() => { fired = !el.dispatchEvent(new MouseEvent('contextmenu', { bubbles: true, cancelable: true, clientX: x, clientY: y, button: 2 })) && !!document.querySelector('.menu'); }, 550); }, true);
  addEventListener('pointermove', e => { if (e.pointerId === id && Math.hypot(e.clientX - x, e.clientY - y) > 8) off(); }, true); for (const n of ['pointerup', 'pointercancel']) addEventListener(n, off, true); addEventListener('scroll', off, true);
  // the lift that ends the hold isn't a tap on what was held
  addEventListener('click', e => { if (fired) { fired = false; e.preventDefault(); e.stopImmediatePropagation(); } }, true); }
if (typeof window !== 'undefined' && 'ongesturestart' in window) holdForMenu();
