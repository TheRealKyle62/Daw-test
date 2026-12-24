"""Lists every test as (file, title), including titles built from loops as their literal template."""
import re,glob
PAT=re.compile(r"(?<![\w.])(?:test|it)(?:\.(?:slow|skip|fixme|each\([^)]*\)))?\(\s*(['\"`])((?:\\.|(?!\1).)*)\1\s*,")
def bodies():
    out=[]
    for f in sorted(glob.glob('tests/unit/*.test.ts')+glob.glob('tests/e2e/*.spec.ts')):
        s=open(f).read(); ms=list(PAT.finditer(s)); n=f.split('/')[-1].split('.')[0]+('' if 'unit' in f else '.e2e')
        for k,m in enumerate(ms):
            if re.match(r'(?:test|it)\.(?:skip|fixme|todo)',m[0]): continue  # a skipped test proves nothing
            out.append((n,m[2],s[m.start():ms[k+1].start() if k+1<len(ms) else len(s)]))
    return out
def titles():
    out=[]
    for f in sorted(glob.glob('tests/unit/*.test.ts')+glob.glob('tests/e2e/*.spec.ts')):
        s=open(f).read()
        for m in re.finditer(r"(?<![\w.])(?:test|it)(?:\.(?:slow|skip|fixme|each\([^)]*\)))?\(\s*(['\"`])((?:\\.|(?!\1).)*)\1\s*,",s):
            out.append((f.split('/')[-1].split('.')[0]+('' if 'unit' in f else '.e2e'),m[2]))
    return out
if __name__=='__main__':
    last=None
    for f,t in titles():
        if f!=last: print(f'\n[{f}]'); last=f
        print(' -',t)
