"""Reads an AAF with pyaaf2, an independent reader, and prints what it found as JSON."""
import io, json, sys, wave
import aaf2
def walk(seg, pos, out, gain=1.0):
    k = type(seg).__name__
    if k == 'OperationGroup':
        g = gain
        for p in seg.parameters:
            g = 'varying' if type(p).__name__ == 'VaryingValue' else round(float(p.value) * g, 6)
        walk(list(seg.segments)[0], pos, out, g)
    elif k == 'Selector': walk(list(seg['Alternates'].value)[0], pos, out, 'muted')
    elif k == 'SourceClip': out.append([seg.mob.name, pos, seg.length, seg.start, gain])
r = {'tracks': [], 'media': [], 'markers': []}
with aaf2.open(sys.argv[1]) as f:
    c = next(f.content.toplevel()); r['name'] = c.name
    for s in c.slots:
        g = s.segment
        if type(g).__name__ == 'Timecode': r['timecode'] = [g.start, g.fps, g.drop, str(s.edit_rate)]; continue
        if type(s).__name__ == 'EventMobSlot': r['markers'] = [[m['Position'].value, m['Comment'].value] for m in g.components]; continue
        while type(g).__name__ == 'OperationGroup': g = list(g.segments)[0]
        t = {'name': s.name, 'rate': str(s.edit_rate), 'clips': [], 'transitions': []}; pos = 0
        for x in g.components:
            if type(x).__name__ == 'Transition':
                pos -= x.length; p = list(x['OperationGroup'].value.parameters)[0]; t['transitions'].append([pos, x.length, p.interpolationdef.name])
            else: walk(x, pos, t['clips']); pos += x.length
        assert pos == g.length, (pos, g.length); r['tracks'].append(t)
    for m in f.content.sourcemobs():
        d = {'name': m.name, 'length': m.descriptor.length, 'bytes': 0}
        for l in m.descriptor.locator if 'Locator' in m.descriptor else []: d['url'] = l['URLString'].value
        if m.essence:
            b = m.essence.open('r').read(); w = wave.open(io.BytesIO(b)); n = w.readframes(w.getnframes())
            d.update(bytes=len(b), wav=[w.getframerate(), w.getnchannels(), w.getsampwidth(), w.getnframes()], first=[int.from_bytes(n[i:i + 3], 'little', signed=True) for i in (0, 3)])
        r['media'].append(d)
print(json.dumps(r))
