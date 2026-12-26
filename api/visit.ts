// Tells the site's owner, in Discord, roughly where a visitor is. Vercel works the place out from the IP address and passes it in headers.
// The address itself is never sent, stored or logged. The webhook's address is a secret: it lives in the VISIT_WEBHOOK setting on Vercel, never in this repository.
import { createHash, randomBytes } from 'node:crypto';
const GAP = 30 * 60_000, salt = randomBytes(16), seen = new Map<string, number>();
const BOTS = /bot|crawl|spider|slurp|preview|headless|lighthouse|monitor|curl|wget|python|facebookexternalhit|vercel/i;
const clean = (s: string | null) => { if (!s) return ''; try { s = decodeURIComponent(s); } catch { /* not encoded */ } return s.replace(/[\u0000-\u001f<>@`*_~|\\[\]()]/g, '').trim().slice(0, 80); };
const name = (type: 'country' | 'region', code: string) => { try { return new Intl.DisplayNames(['en'], { type: 'region' }).of(code) ?? code; } catch { return code; } };
/** "Edinburgh, Scotland, United Kingdom", or as much of that as is known */
export function place(h: Headers): { text: string; country: string } { const country = clean(h.get('x-vercel-ip-country')).toUpperCase(), city = clean(h.get('x-vercel-ip-city')), region = clean(h.get('x-vercel-ip-country-region')); const nation = country === 'GB' ? ({ SCT: 'Scotland', ENG: 'England', WLS: 'Wales', NIR: 'Northern Ireland' } as Record<string, string>)[region] ?? '' : ''; return { text: [city, nation || (country === 'US' ? region : ''), country && name('country', country)].filter(Boolean).join(', ') || 'an unknown place', country }; }
const flag = (c: string) => (/^[A-Z]{2}$/.test(c) ? String.fromCodePoint(...[...c].map(x => 0x1f1a5 + x.charCodeAt(0))) + ' ' : '');
const done = (status = 204) => new Response(null, { status, headers: { 'Cache-Control': 'no-store' } });
export async function POST(req: Request): Promise<Response> {
  const h = req.headers, hook = process.env.VISIT_WEBHOOK; if (h.get('sec-fetch-site') !== 'same-origin') return done(403); if (!hook || BOTS.test(h.get('user-agent') ?? 'bot')) return done();
  // reloads within half an hour count once. Only a scrambled form is kept, in memory, with a key that dies with this process
  const now = Date.now(), id = createHash('sha256').update(salt).update(h.get('x-real-ip') ?? h.get('x-forwarded-for') ?? '').digest('hex'); for (const [k, t] of seen) if (now - t > GAP) seen.delete(k); if (seen.has(id)) return done(); seen.set(id, now);
  const p = place(h), who = /^\d{15,21}$/.test(process.env.VISIT_MENTION?.trim() ?? '') ? process.env.VISIT_MENTION!.trim() : ''; /* the one person to ping, by Discord user ID */ try { const r = await fetch(hook, { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify({ content: `${who && `<@${who}> `}${flag(p.country)}Someone opened Browser DAW from **${p.text}**`, allowed_mentions: { parse: [], users: who ? [who] : [] } }), signal: AbortSignal.timeout(5000) }); if (!r.ok) console.error('Discord refused the visit message:', r.status); } catch (e) { console.error('Discord could not be reached:', (e as Error).name); }
  return done(); }
