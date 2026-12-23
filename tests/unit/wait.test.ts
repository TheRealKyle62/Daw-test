import { describe, expect, it } from 'vitest';
import { ringSpan, within } from '../../src/audio/wait';
import { posAt, untilWrap } from '../../src/audio/clips';
describe('waiting for the engine', () => {
  it('gives up with the message given, and passes results and failures on', async () => { await expect(within(new Promise(() => {}), 20, 'too slow')).rejects.toThrow('too slow'); await expect(within(Promise.resolve(3), 20, 'x')).resolves.toBe(3); await expect(within(Promise.reject(new Error('own')), 20, 'x')).rejects.toThrow('own'); });
  it('reports what the recording ring has overwritten', () => { expect(ringSpan(0, 1000, 4096, 512)).toEqual({ from: 0, lost: 0 }); expect(ringSpan(0, 3584, 4096, 512)).toEqual({ from: 0, lost: 0 }); expect(ringSpan(100, 10000, 4096, 512)).toEqual({ from: 6416, lost: 6316 }); });
  it('moving a loop at sample `at` keeps the place it is taken at', () => { const at = 70000, old = { start: 1000, ls: 5000, le: 30000 }, p = posAt(at, old.start, old.ls, old.le); for (const [ls, le] of [[2000, 90000], [0, 0], [p - 10, p + 1]]) { expect(posAt(at, p - at, ls, le)).toBe(p); if (le) expect(posAt(at + untilWrap(p, p - at, ls, le), p - at, ls, le)).toBe(ls); } });
});
