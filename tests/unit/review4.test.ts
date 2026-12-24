import { describe, expect, it } from 'vitest';
import { validateSession } from '../../src/model/validate';
import { makeClip, makeSession, makeTrack } from '../../src/model/factory';
import { overLimit } from '../../src/model/limits';
import { commands, registerCommand } from '../../src/model/commands';
import { ZipWriter, readZip } from '../../src/features/io/zip';
import { compileGraph, scriptGate } from '../../src/audio/graph';
const withMedia = (file: string, id = 'm') => { const s: any = makeSession(), t = makeTrack('audio', 'a'); s.id = 'mine'; s.media[id] = { id, name: 'x', kind: 'audio', length: 100, channels: 1, sampleRate: 48000, file }; t.playlists[0].clips.push(makeClip({ mediaId: id, start: 0, length: 50 })); s.tracks.unshift(t); return s; };
describe('a session can only reach its own audio', () => {
  it('media pointing into another session, a parent folder or a session file is pulled back or dropped', () => {
    for (const f of ['sessions/other/media/secret.f32', 'sessions/other/session.json', 'secret.f32', '/sessions/other/media/secret.f32', 'sessions/mine/media/sub/secret.f32', 'tmp/secret.f32']) { const v = validateSession(withMedia(f), 'mine'); expect(v.session.media.m.file).toMatch(/^sessions\/mine\/media\/[^/]+$/); expect(v.fixed.join()).toContain('pointed outside'); }
    for (const f of ['../secret.f32', 'sessions/mine/media/../../other/media/secret.f32', 'sessions\\other\\x']) expect(Object.keys(validateSession(withMedia(f), 'mine').session.media)).toEqual([]); });
  it('the folder it was opened from decides, not the id written in the file', () => { const s = withMedia('sessions/victim/media/secret.f32'); s.id = 'victim'; expect(validateSession(s, 'mine').session.media.m.file).toBe('sessions/mine/media/secret.f32'); });
  it('a media id that is really a path is dropped, and ordinary sessions are untouched', () => { expect(Object.keys(validateSession(withMedia('x.f32', '../../victim/media/a'), 'mine').session.media)).toEqual([]); const ok = withMedia('sessions/mine/media/m.f32'); const v = validateSession(ok, 'mine'); expect(v.session.media.m.file).toBe('sessions/mine/media/m.f32'); expect(v.fixed).toEqual([]); });
});
it('an archive that names the same file twice is refused', async () => { const p: any[] = [], z = new ZipWriter(b => void p.push(b.slice())); await z.add('session.json', '{"a":1}'); await z.add('session.json', '{"a":2}'); await z.end(); await expect(readZip(new Blob(p))).rejects.toThrow(/twice/); });
it('effects on surround buses count once per channel pair, and modulators have a limit', () => {
  const s: any = makeSession(); s.buses.push({ id: 'b', name: 'Wide', format: '7.1.4' }); for (let k = 0; k < 90; k++) { const t: any = makeTrack('aux', `x${k}`); t.input = 'b'; t.inserts = Array.from({ length: 10 }, (_, i) => ({ id: `${k}/${i}`, fx: 'eq', params: [], bypass: false })); s.tracks.push(t); } expect(overLimit(s)).toMatch(/pair of channels/); for (const t of s.tracks) if (t.input === 'b') t.input = null; expect(overLimit(s)).toBeNull();
  const m: any = makeSession(), t: any = makeTrack('aux', 'm'); t.ext = { mods: Array.from({ length: 513 }, () => ({})) }; m.tracks.push(t); expect(overLimit(m)).toMatch(/512 modulators/); });
it('script code stays out of the engine until something says it may run', () => { const s: any = makeSession(), t = makeTrack('aux', 'x'); t.inserts[0] = { id: 'i', fx: 'script', params: [], bypass: false, ext: { code: 'return {}' } } as any; s.tracks.unshift(t); expect(scriptGate.allowed('return {}')).toBe(false); expect(JSON.stringify(compileGraph(s))).not.toContain('return {}'); });
it('two commands with one id are reported in every build', () => { const was = console.error, said: string[] = []; console.error = (m: string) => void said.push(m); try { registerCommand({ id: 'zz.a', title: 'A', run() {} }); registerCommand({ id: 'zz.a', title: 'B', run() {} }); } finally { console.error = was; } expect(said.join()).toContain('zz.a'); expect(commands().filter(c => c.id === 'zz.a').length).toBe(1); });
