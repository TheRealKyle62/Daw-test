"""Makes tests/fixtures/aaf/*.aaf.gz with pyaaf2: small AAFs laid out the way Premiere, Media Composer and Resolve lay
theirs out, judged from sample files those programs wrote. They are imitations, not files from the programs.
Needs: pip install pyaaf2"""
import gzip, io, math, os, struct, sys, tempfile, wave
import aaf2
from aaf2.auid import AUID
from fractions import Fraction
from aaf2.rational import AAFRational
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '../tests/fixtures/aaf'); TMP = tempfile.mkdtemp()
G, P, X, CC = '9d2ea894-0968-11d3-8a38-0050040ef7d2', '9d2ea893-0968-11d3-8a38-0050040ef7d2', '0c3bea41-fc05-11d2-8a29-0050040ef7d2', '6b46dd7a-132d-4856-ab1b-8b751d8462ec'
AMP, PAN, LEV = 'e4962321-2267-11d3-8a4c-0050040ef7d2', 'e4962322-2267-11d3-8a4c-0050040ef7d2', 'e4962320-2267-11d3-8a4c-0050040ef7d2'
def wav(n, ch, f, rate=48000):
    p = os.path.join(TMP, f'{f}.wav'); w = wave.open(p, 'wb'); w.setparams((ch, 2, rate, 0, 'NONE', '')); w.writeframes(b''.join(struct.pack('<h', int(9000 * math.sin(2 * math.pi * (f + c * 100) * i / rate))) for i in range(n) for c in range(ch))); w.close(); return p
def R(x): q = Fraction(x).limit_denominator(100000); return AAFRational(q.numerator, q.denominator)
def defs(f):
    d, m = f.dictionary, f.metadict
    for a, n in ((AMP, 'Amplitude'), (PAN, 'Pan'), (LEV, 'Level')): d.register_def(f.create.ParameterDef(AUID(a), n, n, m.lookup_typedef('Rational')))
    for a, n in (('5b6c85a4-0ede-11d3-80a9-006008143e6f', 'Linear'), ('c09153f7-bd18-4e5a-ad09-cbdd654fa001', 'Power')): d.register_def(f.create.InterpolationDef(AUID(a), n, n))
    for a, n, k in ((G, 'Mono Audio Gain', 1), (P, 'Mono Audio Pan', 1), (X, 'Mono Audio Dissolve', 2), (CC, 'Audio Channel Combiner', 2), ('12345678-0968-11d3-8a38-0050040ef7d2', 'Audio Warp', 1), ('22345678-0968-11d3-8a38-0050040ef7d2', 'EQ 3-Band', 1)):
        o = f.create.OperationDef(AUID(a), n, n); d.register_def(o); o['DataDefinition'].value = d.lookup_datadef('sound'); o['IsTimeWarp'].value = 'Warp' in n; o['NumberInputs'].value = k; o['Bypass'].value = 0
def const(f, a, v): p = f.create.ConstantValue(); p['Definition'].value = AUID(a); p['Value'].value = R(v); return p
def vary(f, a, pts, interp='Linear'):
    p = f.create.VaryingValue(); p['Definition'].value = AUID(a); p['Interpolation'].value = f.dictionary.lookup_interperlationdef(interp); l = []
    for t, v in pts: c = f.create.ControlPoint(); c['Time'].value = R(t); c['Value'].value = R(v); l.append(c)
    p['PointList'].value = l; return p
def op(f, a, n, segs, params=()):
    o = f.create.OperationGroup(f.dictionary.lookup_operationdef(AUID(a)), n, 'sound')
    for s in segs: o.segments.append(s)
    for p in params: o.parameters.append(p)
    return o
def fade(f, n, interp='Linear'): t = f.create.Transition(); t.media_kind = 'sound'; t.length = n; t['CutPoint'].value = n // 2; t['OperationGroup'].value = op(f, X, n, [], [vary(f, LEV, ((0, 0), (1, 1)), interp)]); return t
def seq(f, *c):
    s = f.create.Sequence('sound'); n = 0
    for x in c: s.components.append(x); n += -x.length if type(x).__name__ == 'Transition' else x.length
    s.length = n; return s
def tl(c, rate, seg, name='', phys=1): s = c.create_timeline_slot(rate); s.segment = seg; s.name = name; s['PhysicalTrackNumber'].value = phys; return s
def save(name, make):
    p = os.path.join(TMP, name)
    with aaf2.open(p, 'w') as f: defs(f); make(f)
    open(os.path.join(OUT, name + '.gz'), 'wb').write(gzip.compress(open(p, 'rb').read(), 9, mtime=0))
def tc(f, c, rate, fps, start, drop=False): t = f.create.Timecode(fps, drop=drop, length=100000); t.start = start; tl(c, rate, t)
def top(f, name): c = f.create.CompositionMob(name); c['UsageCode'].value = 'Usage_TopLevel'; f.content.mobs.append(c); return c
def linked(f, name, url, ch, n, rate, masters=1):
    s = f.create.SourceMob(name); d = f.create.PCMDescriptor(); d['Channels'].value = ch; d['BlockAlign'].value = ch * 2; d['SampleRate'].value = rate; d['AudioSamplingRate'].value = rate; d['QuantizationBits'].value = 16; d['AverageBPS'].value = rate * ch * 2; d['Length'].value = n; l = f.create.NetworkLocator(); l['URLString'].value = url; d['Locator'].append(l); s.descriptor = d; sl = s.create_timeline_slot(rate); sl.segment = f.create.SourceClip(length=n, media_kind='sound'); f.content.mobs.append(s)
    m = f.create.MasterMob(name); f.content.mobs.append(m)
    for i in range(masters): x = m.create_timeline_slot(rate); x.segment = s.create_source_clip(1, 0, n); x['PhysicalTrackNumber'].value = i + 1
    return m
def premiere(f):
    """Whole-frame rate, track pan around each sequence, level as a two-point curve, WAVE stored inside with its own header"""
    c = top(f, 'Premiere cut'); c.name = 'Premiere cut'; tc(f, c, 25, 25, 0); s = f.create.SourceMob('tone.wav'); f.content.mobs.append(s); data = open(wav(96000, 1, 440), 'rb').read(); d = f.create.WAVEDescriptor(); d['Summary'].value = bytearray(data[:44]); d['SampleRate'].value = 48000; d['Length'].value = 96000; s.descriptor = d; e, sl = s.create_essence(48000, 'sound'); sl.segment.length = 96000; e.open('w').write(data)
    s.descriptor = d; m = f.create.MasterMob('tone.wav'); f.content.mobs.append(m); x = m.create_timeline_slot(48000); x.segment = s.create_source_clip(1, 0, 96000)
    cl = lambda a, n, g=((0, 1), (1, 1)): op(f, G, n, [m.create_source_clip(1, a, n)], [vary(f, AMP, g)])
    for y in (0,):
        a = f.create.SourceClip(5, 20, m.mob_id, 1, 'sound'); b = f.create.SourceClip(10, 20, m.mob_id, 1, 'sound')
        q = seq(f, f.create.Filler('sound', 30), fade(f, 5, 'Power'), op(f, G, 20, [a], [vary(f, AMP, ((0, 2), (1, 2)))]), fade(f, 8), op(f, G, 20, [b], [vary(f, AMP, ((0, 1), (.5, .25), (1, 1)))]), fade(f, 5), f.create.Filler('sound', 10)); tl(c, 25, op(f, P, q.length, [q], [vary(f, PAN, ((0, .25), (1, .25)))]), 'Audio 1')
def avid(f):
    """23.976, one-hour start, tape sources, muted clip, unknown effect, warp, subclip, stereo through a combiner, locators"""
    r = Fraction(24000, 1001); c = top(f, 'Avid reel'); tc(f, c, r, 24, 86400); tape = f.create.SourceMob(); tape.create_tape_slots('TAPE7', r, 24, media_kind='sound'); tape.slots[1].segment.start = 172800; f.content.mobs.append(tape); m = f.create.MasterMob('Line 4'); f.content.mobs.append(m); m.import_audio_essence(wav(96096, 1, 300), 48000)
    src = [x for x in f.content.sourcemobs() if x.name != 'TAPE7'][0]; src.slots[0].segment = tape.create_source_clip(1, 0, 96096); src.slots[0].segment.length = 96096; k = lambda a, n: f.create.SourceClip(a, n, m.mob_id, m.slots[0].slot_id, 'sound')
    sub = f.create.CompositionMob('Line 4.Sub'); sub['UsageCode'].value = 'Usage_SubClip'; f.content.mobs.append(sub); tl(sub, r, op(f, G, 24, [k(12, 24)], [const(f, AMP, 3)])); mute = f.create.Selector(); mute.media_kind = 'sound'; mute.length = 6; mute['Selected'].value = f.create.Filler('sound', 6); mute['Alternates'].append(k(0, 6))
    tl(c, r, seq(f, k(2, 10), mute, op(f, '22345678-0968-11d3-8a38-0050040ef7d2', 8, [k(4, 8)]), op(f, '12345678-0968-11d3-8a38-0050040ef7d2', 8, [k(20, 8)]), op(f, G, 12, [f.create.SourceClip(3, 12, sub.mob_id, 1, 'sound')], [const(f, AMP, .5)])), 'A1')
    st = linked(f, 'Atmos.wav', 'file:///D%3A/Avid%20MediaFiles/Atm%c3%b4s.wav', 2, 96000, 48000, 2); tl(c, r, seq(f, f.create.Filler('sound', 24), op(f, CC, 24, [f.create.SourceClip(1, 24, st.mob_id, i + 1, 'sound') for i in (0, 1)])), 'A2', 2)
    e = f.create.EventMobSlot(); e['EditRate'].value = r; e['SlotID'].value = 50; q = f.create.Sequence('DescriptiveMetadata'); mk = f.create.DescriptiveMarker(); mk['Position'].value = 24; mk['Comment'].value = 'Fix this'; mk.media_kind = 'DescriptiveMetadata'; mk.length = 1; q.components.append(mk); q.length = 1; e.segment = q; c.slots.append(e)
    v = c.create_picture_slot(r); pic = f.create.MasterMob('Shot 1'); f.content.mobs.append(pic); ps = f.create.SourceMob('Shot 1 file'); f.content.mobs.append(ps); pd = f.create.CDCIDescriptor(); [pd.__getitem__(a).__setattr__('value', b) for a, b in (('SampleRate', r), ('Length', 500), ('StoredWidth', 1920), ('StoredHeight', 1080), ('ComponentWidth', 8), ('HorizontalSubsampling', 2), ('FrameLayout', 'FullFrame'), ('VideoLineMap', [42, 0]), ('ImageAspectRatio', '16/9'))]; ps.descriptor = pd; z = ps.create_timeline_slot(r); z.segment = tape.create_source_clip(1, 0, 500, 'picture'); z = pic.create_timeline_slot(r); z.segment = ps.create_source_clip(1, 0, 500, 'picture')
    for a, n in ((10, 24), (100, 48)): v.segment.components.append(f.create.SourceClip(a, n, pic.mob_id, 1, 'picture'))
def resolve(f):
    """Sample-rate edit units on the clips' masters, linked media, a clip whose level is a constant, two top-level sequences and one nested"""
    c = top(f, 'Resolve timeline'); tc(f, c, 24, 24, 86400); m = linked(f, 'dx.wav', 'file://localhost/C:/Media/dx.wav', 1, 441000, 44100); k = lambda a, n: f.create.SourceClip(a, n, m.mob_id, 1, 'sound')
    n = f.create.CompositionMob('Nest'); f.content.mobs.append(n); tl(n, 44100, seq(f, f.create.Filler('sound', 44100), k(22050, 44100), k(0, 44100))); tl(c, 24, seq(f, op(f, G, 24, [k(0, 24)], [const(f, AMP, 2)]), f.create.Filler('sound', 24), f.create.SourceClip(36, 24, n.mob_id, 1, 'sound')), 'Audio 1'); d = top(f, 'Second'); tc(f, d, 24, 24, 0); tl(d, 24, seq(f, k(0, 48)), 'Only')
def cut(shots):
    """Picture only, 25 fps from 01:00:00:00. Each shot: name, first source frame, length, dissolve in"""
    def make(f):
        c = top(f, 'Cut'); tc(f, c, 25, 25, 90000); v = c.create_picture_slot(25); ms = {}
        x = f.create.OperationDef(AUID('0c3bea40-fc05-11d2-8a29-0050040ef7d2'), 'Video Dissolve', ''); f.dictionary.register_def(x); x['DataDefinition'].value = f.dictionary.lookup_datadef('picture'); x['NumberInputs'].value = 2; x['Bypass'].value = 0; x['IsTimeWarp'].value = False
        for name, a, n, d in shots:
            if name not in ms:
                s = f.create.SourceMob(name + '.mov'); q = f.create.ImportDescriptor(); s.descriptor = q; f.content.mobs.append(s); z = s.create_timeline_slot(25); z.segment = f.create.SourceClip(length=5000, media_kind='picture'); m = ms[name] = f.create.MasterMob(name); f.content.mobs.append(m); z = m.create_timeline_slot(25); z.segment = s.create_source_clip(1, 0, 5000, 'picture')
            if d: t = f.create.Transition(); t.media_kind = 'picture'; t.length = d; t['CutPoint'].value = d // 2; o = f.create.OperationGroup(f.dictionary.lookup_operationdef(x.auid), d, 'picture'); t['OperationGroup'].value = o; v.segment.components.append(t)
            v.segment.components.append(f.create.SourceClip(a, n, ms[name].mob_id, 1, 'picture'))
        v.segment.length = sum(x[2] - x[3] for x in shots)
    return make
for n, g in (('cut-old.aaf', cut([('Shot A', 0, 100, 0), ('Shot B', 50, 100, 0), ('Shot C', 10, 100, 0)])), ('cut-new.aaf', cut([('Shot B', 50, 110, 0), ('Shot A', 20, 60, 10)])), ('premiere.aaf', premiere), ('avid.aaf', avid), ('resolve.aaf', resolve)): save(n, g)
