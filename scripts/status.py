#!/usr/bin/env python3
"""Updates the ticks in docs/FEATURES.md and the progress table in ROADMAP.md.
A feature is DONE only when it works and an automated test covers it. Everything not listed below is done."""
import re
PARTIAL = {
 'SES-14':'Dropping files on the timeline and tracks works. Dragging from the clip list is untested','SES-17':'Scene and take are read. Channel names are not used',
 'TRK-06':'Drives instrument tracks. Sending to hardware is untested','EDT-29':'Replaces clips. Untested on every matching clip at once',
 'REC-08':'Up to 8 channels are coded. Never tried on a real interface','REC-15':'Click and count-in work. No choice of click sound or routing','REC-17':'MIDI only, not audio',
 'MIX-03':'Dual pan works. One pan law (-3 dB), no choice','MIX-13':'Buses are named and saved. One stereo hardware output','MIX-19':'Level, dim, mono and mute work. Speaker switching is untested',
 'AUT-10':'Capture is tested. Preview is built but untested','AUT-11':'Built, untested','VID-11':'Second window works. Full screen is untested',
 'FX-28':'Works with speed and distance controls. No path editor','MID-04':'Built, untested','MID-15':'Sends clock and MTC. Untested with hardware','MID-16':'Built, untested','INS-03':'No separate output per pad','INS-09':'Menu of presets. No tags or search',
 'PST-05':'CSV both ways. PDF through the print dialog','PST-13':'EDL cuts only. No AAF or dissolves','UIX-10':'Controls are named and the shell works by keyboard. Timeline editing by screen reader is not solved',
 'COL-04':'Backups can be browsed and restored. No side-by-side compare',
}
NOT = {
 'SES-03','TRK-12','EDT-30','EDT-40','REC-19','MIX-15','MIX-17','MIX-20','AUT-14','MID-08','MID-11','INS-10','PST-08','PST-14','PST-15','PST-16','PST-17','PST-18','PST-19','PST-20','PST-24','TPR-14','EXP-12','EXP-13','PLG-08','PLG-09','COL-01','COL-02','COL-03','COL-05','COL-06','UIX-11','UIX-14'}
NAMES=['Foundations','Playback and session core','Video','Editing','Mixing, routing and automation','Recording','Built-in effects','Export and exchange','MIDI and instruments','Post-production','Time, pitch and restoration','Plugins and scripting','Game audio tools','Collaboration (optional)','Finish']
f='docs/FEATURES.md'; t=open(f).read(); ph={}; seen=set(); lines=[]
for l in t.split('\n'):
    m=re.match(r'\| (☐|✅|🟡) \| ([A-Z]+-\d+) \|(.*)\| (\d+) \| ([ABC]) \|$',l)
    if m:
        i=m[2]; seen.add(i); st='☐' if i in NOT else '🟡' if i in PARTIAL else '✅'; d=ph.setdefault(int(m[4]),[0,0,0]); d['✅🟡☐'.index(st)]+=1
        body=re.sub(r' \*\*Still missing:.*?\*\*','',m[3]).rstrip(' ')
        body=re.sub(r' <br>_.*?_$','',body)
        if st=='🟡': body+=f' <br>_{PARTIAL[i]}_'
        l=f'| {st} | {i} |{body} | {m[4]} | {m[5]} |'
    lines.append(l)
assert not (set(PARTIAL)|NOT)-seen
t='\n'.join(lines); t=re.sub(r'Boxes are ticked only when.*',"✅ works and has a passing test. 🟡 partly there, or built but untested. ☐ not built.",t); open(f,'w').write(t)
tot=[sum(v[k] for v in ph.values()) for k in range(3)]
tab=['| Phase | ✅ Done | 🟡 Partly | ☐ Not yet |','|---|---|---|---|']+[f'| {p}. {NAMES[p]} | {v[0]} | {v[1]} | {v[2]} |' for p,v in sorted(ph.items())]+[f'| **All {sum(tot)} features** | **{tot[0]}** | **{tot[1]}** | **{tot[2]}** |']
r=open('ROADMAP.md').read(); r=re.sub(r'<!--progress-->.*?<!--/progress-->','<!--progress-->\n'+'\n'.join(tab)+'\n<!--/progress-->',r,flags=re.S); open('ROADMAP.md','w').write(r); print(tot)
