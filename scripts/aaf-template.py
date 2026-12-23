"""Makes src/features/io/aaf-template.bin: an empty AAF holding the standard class, type and effect definitions that
other programs expect to find in every file. Definitions come from pyaaf2 (MIT licence, github.com/markreidvfx/pyaaf2).
Needs: pip install pyaaf2. Run it again only if the definitions need to change."""
import gzip, os, sys, tempfile
import aaf2
from aaf2.auid import AUID
from aaf2.rational import AAFRational  # noqa: F401
p = os.path.join(tempfile.mkdtemp(), 't.aaf')
with aaf2.open(p, 'w', extensions=False) as f:
    d, m = f.dictionary, f.metadict
    params = {}
    for name, desc, id in [('Amplitude', 'Linear gain', 'e4962321-2267-11d3-8a4c-0050040ef7d2'), ('Pan', '0 is left, 1 is right', 'e4962322-2267-11d3-8a4c-0050040ef7d2'), ('Level', 'Mix level', 'e4962320-2267-11d3-8a4c-0050040ef7d2')]:
        x = f.create.ParameterDef(AUID(id), name, desc, m.lookup_typedef('Rational')); d.register_def(x); params[name] = x
    for name, id in [('Linear', '5b6c85a4-0ede-11d3-80a9-006008143e6f'), ('Power', 'c09153f7-bd18-4e5a-ad09-cbdd654fa001')]:
        d.register_def(f.create.InterpolationDef(AUID(id), name, name))
    for name, id, n, ps in [('Mono Audio Gain', '9d2ea894-0968-11d3-8a38-0050040ef7d2', 1, ['Amplitude']), ('Mono Audio Pan', '9d2ea893-0968-11d3-8a38-0050040ef7d2', 1, ['Pan']), ('Mono Audio Dissolve', '0c3bea41-fc05-11d2-8a29-0050040ef7d2', 2, ['Level'])]:
        o = f.create.OperationDef(AUID(id), name, name); d.register_def(o)
        o['DataDefinition'].value = d.lookup_datadef('sound'); o['IsTimeWarp'].value = False; o['NumberInputs'].value = n; o['Bypass'].value = 0
        o['OperationCategory'].value = 'OperationCategory_Effect'
        o['ParametersDefined'].value = [params[x] for x in ps]
    c = f.create.CodecDef(d, AUID('820f09b1-eb9b-11d2-809f-006008143e6f'), 'WAVE Codec', 'RIFF WAVE'); d.register_def(c)
    c['FileDescriptorClass'].value = m.lookup_classdef('WAVEDescriptor'); c['DataDefinitions'].value = [d.lookup_datadef('sound')]
b = open(p, 'rb').read()
out = os.path.join(os.path.dirname(os.path.abspath(__file__)), '../src/features/io/aaf-template.bin')
open(out, 'wb').write(gzip.compress(b, 9, mtime=0)); print(len(b), os.path.getsize(out))
with aaf2.open(p) as f: print(f.weakref_table, [x.name for x in f.dictionary['OperationDefinitions'].value], f.dictionary.lookup_containerdef('AAF'), [x.name for x in f.dictionary['CodecDefinitions'].value], [x.name for x in f.dictionary['ContainerDefinitions'].value if not 'MXF' in x.name])
