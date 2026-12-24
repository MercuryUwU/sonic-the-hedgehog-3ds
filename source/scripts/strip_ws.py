import re,sys
p,keep=sys.argv[1],{int(x,16) for x in sys.argv[2:]}
t=open(p).read()
# drop every presentation-only widescreen site; keep the listed game_hook addresses
parts=re.split(r'(?m)^(?=\[\[?\w)',t)
out=[]
for s in parts:
    if s.startswith('[[widescreen_site]]'):
        a=re.search(r'addr\s*=\s*(0x[0-9A-Fa-f]+)',s)
        if a and int(a.group(1),16) in keep: out.append(s)
        else: out.append('\n')
        continue
    if s.startswith('[widescreen]'): continue
    out.append(s)
open(p,'w').write(''.join(out))
