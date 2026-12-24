import re,bisect,sys,collections
b=open('/root/b/s2d2/s2built.bin','rb').read();r=open('/root/roms/sonic2.bin','rb').read()
U='/root/s/SonicTheHedgehog2Recomp/game/';OUT='/root/w/s2/game/'
def labels(p):
  a={};n={};cnt=collections.Counter()
  for l in open(p,errors='replace'):
    m=re.match(r"^\s*\d+/\s*([0-9A-F]+)\s*:\s+(?:\(MACRO\)\s*)?([A-Za-z_][\w.]*):",l)
    if m:
      x=int(m[1],16)
      if x<0x100000 and m[2] not in n: n[m[2]]=x;a.setdefault(x,m[2])
  return a,n
A2,N2=labels('/root/b/s2d2/s2.lst');A1,N1=labels('/root/b/s2d1/s2.lst')
k1=sorted(A1);k2=sorted(A2)
def to(a,ks,A,N):
  i=bisect.bisect_right(ks,a)-1
  while i>=0 and A[ks[i]] not in N:i-=1
  return N[A[ks[i]]]+a-ks[i]
r1to2=lambda a:to(a,k1,A1,N2)
r2to1=lambda a:to(a,k2,A2,N1)
# ---- segments src->rom : global alignment by unique 5-word shapes, then growth
W=lambda x,i:x[i:i+2]
END=0x43000
def index(x,L):
  d=collections.defaultdict(list)
  for i in range(0x300,END,2): d[x[i:i+L]].append(i)
  return d
ib=index(b,10);ir=index(r,10)
pairs=sorted((v[0],ir[k][0]) for k,v in ib.items() if len(v)==1 and len(ir.get(k,()))==1 and abs(v[0]-ir[k][0])<400)
# longest increasing chain
import bisect as B
tails=[];idx=[];prev=[None]*len(pairs)
for n,(s,t) in enumerate(pairs):
  p=B.bisect_left(tails,t)
  if p==len(tails): tails.append(t);idx.append(n)
  else: tails[p]=t;idx[p]=n
  prev[n]=idx[p-1] if p else None
ch=[];n=idx[-1]
while n is not None: ch.append(pairs[n]);n=prev[n]
ch.reverse();cs=[c[0] for c in ch]
print('anchors',len(ch),'of',len(pairs))
OPS=lambda x,i:x[i:i+2]
def good(a,z):
  if W(b,a)==W(r,z): return True
  p,q=b[a],r[z]
  return p==q and (p>>4)==6          # short branch, other distance
def m(a):
  """rom address of src address a, and whether the word there agrees"""
  i=B.bisect_right(cs,a)-1
  o=[]
  for k in (i,i+1):
    if 0<=k<len(ch): o.append(ch[k][1]-ch[k][0])
  o=list(dict.fromkeys(o))
  def sc(d): return sum(W(b,a+2*k)==W(r,a+d+2*k) for k in range(12))
  if a>=END or a<0x300: return a,W(b,a)==W(r,a)
  o.sort(key=lambda d:(-good(a,a+d),-sc(d)))
  return a+o[0],good(a,a+o[0])
bad=[]
def M(a):
  z,g=m(a)
  if not g: bad.append((a,z))
  return z
nums=lambda s:[int(x,16) for x in s]
# ---- labels
src=open('labels_src.toml').read();up=open(U+'sonic2.disasm_labels.toml').read()
lab1=set(nums(re.findall(r'^\s*(0x[0-9A-F]+),',open('labels1.toml').read(),re.M)))
lup=set(nums(re.findall(r'^\s*(0x[0-9A-F]+),',up,re.M)))
print('labels my rev1 vs upstream: extra',len(lab1-lup),'missing',[hex(x) for x in lup-lab1])
drop={r1to2(x) for x in lab1-lup}
out=[]
for l in src.split('\n'):
  x=re.match(r'^(\s*)(0x[0-9A-F]+)(,.*)$',l)
  if x:
    a=int(x[2],16)
    if a in drop: continue
    z,g=m(a)
    if not g: bad.append((a,z,l.strip()));continue
    l=f'{x[1]}0x{z:06X}{x[3]}'
  out.append(l)
import os;os.makedirs(OUT,exist_ok=True)
open(OUT+'sonic2.disasm_labels.toml','w').write('\n'.join(out))
print('labels dropped, word differs:',len(bad));print([ (hex(q[0]),hex(q[1]),q[2][10:]) for q in bad[:40]]);bad.clear()
# ---- jump tables
def tabs(p):
  t=open(p).read();return [(int(a,16),int(z,16),int(s),f) for a,z,s,f in re.findall(r'start\s*=\s*(0x\w+)\s*\nend\s*=\s*(0x\w+)\s*\nstride\s*=\s*(\d+)\s*\nformat\s*=\s*"(\w+)"',t)]
code=set(nums(x.split()[0] for x in open('code.txt') if x[0]!='#'))
rcode={m(a)[0] for a in code}
t1=set(tabs('jt1.toml'));tu=set(tabs(U+'sonic2.disasm_jumptables.toml'))|set(tabs(U+'sonic2.single_entry_tables.toml'))
false={r1to2(t[0]) for t in t1-tu}
want=[t for t in tabs('jt_src.toml') if t[0] not in false]
have={t[0] for t in want}
for t in sorted(tu-t1):
  s=r1to2(t[0]);
  if s not in have: want.append((s,s+t[1]-t[0],t[2],t[3]));print('added from upstream',hex(t[0]),'->',hex(s))
print('tables',len(tabs('jt_src.toml')),'->',len(want),'upstream',len(tu))
want.sort();res=[];tg=set();probs=[]
for s,e,st,f in want:
  # anchor on the code just before/after: table words themselves can differ
  n=(e-s)//st
  if f=='pcrel16':
    st_targets=[s+int.from_bytes(b[s+2*k:s+2*k+2],'big',signed=True) for k in range(n)]
    best=None
    for d in dict.fromkeys([m(s)[0]-s,m(s-2)[0]-s+2,m(e)[0]-e,m(s-4)[0]-s+4]):
      z=s+d;ok=0
      for k,x in enumerate(st_targets):
        y=z+int.from_bytes(r[z+2*k:z+2*k+2],'big',signed=True)
        ok+= (y==m(x)[0]) or (0<y<END and good(x,y))
      if best is None or ok>best[0]: best=(ok,z)
    ok,z=best
    if ok<n: probs.append((hex(s),hex(z),n,ok))
    tg|={z+int.from_bytes(r[z+2*k:z+2*k+2],'big',signed=True) for k in range(n)}
  else:
    z=m(s)[0]
    for k in range(n):
      q=r[z+4*k:z+4*k+4]
      if q[:2]==b'\x60\x00': tg|={z+4*k,z+4*k+2+int.from_bytes(q[2:],'big',signed=True)}
      else: tg.add(int.from_bytes(q,'big'))
    print(f,hex(s),hex(z),n)
  res.append((z,z+e-s,st,f))
print('tables with unmatched targets',len(probs),probs[:20])
hand=[0x51FC,0x5250,0x9E20,0x13334,0x166EC,0xD40,0xD70,0x384F8,0x3B444]
hx=[m(r1to2(x)) for x in hand];print('hand',[(hex(a),hex(z),g) for a,(z,g) in zip(hand,hx)])
odd=[hex(x) for x in tg if x&1 or not 0x200<=x<END];print('odd targets',odd)
tg={x for x in tg if not x&1 and 0x200<=x<END}
with open(OUT+'sonic2.disasm_jumptables.toml','w') as f:
  for s,e,st,k in res: f.write(f'[[jump_table]]\nstart  = 0x{s:06X}\nend    = 0x{e:06X}\nstride = {st}\nformat = "{k}"\n\n')
  f.write('[functions]\nextra = [\n'+''.join(f'    0x{x:06X},\n' for x in sorted(tg))+']\n')
P=lambda n:hex(m(N2[n])[0])
print({n:P(n) for n in('EntryPoint','MainGameLoop','V_Int','H_Int','Level_MainLoop') if n in N2},'vectors',r[4:8].hex(),r[0x70:0x74].hex(),r[0x78:0x7c].hex())
i2=[m(r1to2(x))[0] for x in hand]
open(OUT+'game.toml','w').write('''# Sonic the Hedgehog 2, Rev B (Sonic Compilation), CRC32 F23AD4B3
[game]
output_prefix = "sonic2"
discovery_files = ["sonic2.disasm_labels.toml", "sonic2.disasm_jumptables.toml"]

[ram_layout]
game_mode      = 0xFFF600
vint_runcount  = 0xFFFE0C
vint_routine   = 0xFFF62A
plc_pending    = 0x000000
initial_ssp    = 0xFFFE00
vbla_stack     = 0xFFFE00
intr_stack     = 0xFFFE00
player_object  = 0xFFB000
level_modes    = [0x08, 0x0C]

[functions]
extra = [
'''+''.join(f'    0x{x:06X},\n' for x in sorted(set(i2+[0x206,0x3ce,0xf1c])))+']\n')
