#!/usr/bin/env python3
"""Writes the ticks in docs/FEATURES.md and the progress table in ROADMAP.md from scripts/evidence.txt.
A feature gets a tick only when a named test exists for it. `--check` changes nothing and fails if anything is out of step (used in CI)."""
import re, sys, os
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')); sys.path.insert(0, 'scripts')
from tests import bodies
T = bodies(); check = '--check' in sys.argv; bad = []; proof = {}; partial = {}
for n, l in enumerate(open('scripts/evidence.txt'), 1):
    l = l.rstrip('\n')
    if not l.strip() or l[0] == '#': continue
    p = [x.strip() for x in l.split(' | ')]
    if l[0] == '~': partial[p[0][1:]] = p[1]; continue
    i, f, t = p[:3]; words = p[3].split(',') if len(p) > 3 else []
    hit = [(title, b) for g, title, b in T if g == f and title == t]
    if not hit: bad.append(f'line {n}: {i}: no test "{t}" in {f}'); continue
    miss = [w for w in words if not any(re.search(r'(?i)(?<![a-z])' + re.escape(w) if w[0].isalpha() else re.escape(w), re.sub(r'([a-z])([A-Z])', r'\1 \2', b)) for _, b in hit)]
    if miss: bad.append(f'line {n}: {i}: "{hit[0][0]}" never mentions {", ".join(miss)}'); continue
    path = f'../tests/e2e/{f[:-4]}.spec.ts' if f.endswith('.e2e') else f'../tests/unit/{f}.test.ts'
    proof.setdefault(i, []).append((path, f[:-4] if f.endswith('.e2e') else f, hit[0][0]))
if bad: print('\n'.join(bad)); sys.exit(1)
NAMES = ['Foundations','Playback and session core','Video','Editing','Mixing, routing and automation','Recording','Built-in effects','Export and exchange','MIDI and instruments','Post-production','Time, pitch and restoration','Plugins and scripting','Game audio tools','Collaboration (optional)','Finish']
f = 'docs/FEATURES.md'; old = open(f).read(); ph = {}; seen = set(); lines = []
for l in old.split('\n'):
    m = re.match(r'\| (☐|✅|🟡) \| ([A-Z]+-\d+) \|(.*)\| (\d+) \| ([ABC]) \|$', l)
    if m:
        i = m[2]; seen.add(i); st = '🟡' if i in partial else '✅' if i in proof else '☐'; ph.setdefault(int(m[4]), [0, 0, 0])['✅🟡☐'.index(st)] += 1
        body = re.sub(r' <br>.*$', '', m[3].rstrip()).rstrip()
        if st == '🟡': body += f' <br>_{partial[i]}_'
        if st == '✅': body += ' <br>' + ', '.join(f'[{n}]({p} "{t.replace(chr(34), chr(39)).replace("|", "/")}")' for p, n, t in proof[i])
        l = f'| {st} | {i} |{body} | {m[4]} | {m[5]} |'
    lines.append(l)
un = (set(proof) | set(partial)) - seen
if un: print('Unknown features:', un); sys.exit(1)
new = re.sub(r'✅ works and has a passing test\..*', '✅ works, and links to a test that covers it (hover for its name). 🟡 partly there. ☐ not built.', '\n'.join(lines)) if '✅ works and has a passing test.' in old else '\n'.join(lines)
tot = [sum(v[k] for v in ph.values()) for k in range(3)]
tab = ['| Phase | ✅ Done | 🟡 Partly | ☐ Not yet |', '|---|---|---|---|'] + [f'| {p}. {NAMES[p]} | {v[0]} | {v[1]} | {v[2]} |' for p, v in sorted(ph.items())] + [f'| **All {sum(tot)} features** | **{tot[0]}** | **{tot[1]}** | **{tot[2]}** |']
r = open('ROADMAP.md').read(); r2 = re.sub(r'<!--progress-->.*?<!--/progress-->', lambda _: '<!--progress-->\n' + '\n'.join(tab) + '\n<!--/progress-->', r, flags=re.S)
if check:
    if new != old or r2 != r: print('The ticks are out of date. Run scripts/status.py'); sys.exit(1)
else: open(f, 'w').write(new); open('ROADMAP.md', 'w').write(r2)
print(tot, 'not built:', ' '.join(sorted(seen - set(proof) - set(partial))))
