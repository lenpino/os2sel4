import re,sys,glob,os
src=open('test/files/test_fat16_escritura.c').read().split('\n')
starts=[(i+1,m.group(1)) for i,l in enumerate(src) for m in [re.match(r'static void (\w+)\(',l)] if m]
def fn(n):
    name='?'
    for s,f in starts:
        if s<=n: name=f
    return name
for m in sys.argv[1:]:
    t=open(os.path.join(os.path.dirname(os.path.abspath(__file__)), f'{m}.txt')).read()
    ls=[int(x) for x in re.findall(r'test_fat16_escritura\.c:(\d+):',t)]
    fs={}
    for n in ls: fs[fn(n)]=fs.get(fn(n),0)+1
    tot=re.search(r'(\d+) fallas',t)
    print(m, tot.group(0) if tot else t.strip()[:80], dict(sorted(fs.items())))
