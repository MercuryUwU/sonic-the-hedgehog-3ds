# True insertions/removals between the source build and the ROM. Words are compared
# by opcode shape: words that are part of a 32-bit address or a branch offset may differ.
import os,re,bisect,sys
h=os.path.expanduser
b=open(h('~/b/s2d2/s2built.bin'),'rb').read();r=open(h('~/roms/sonic2.bin'),'rb').read()
W=lambda x,i:int.from_bytes(x[i:i+2],'big')
lab={}
for l in open(h('~/b/s2d2/s2.lst'),errors='replace'):
  m=re.match(r"^\s*(?:\(\d+\))?\s*\d+/\s*([0-9A-F]+)\s*:\s+(?:\(MACRO\)\s*)?([A-Za-z_][\w.]*):",l)
  if m: lab.setdefault(int(m[1],16),m[2])
ks=sorted(lab)
def L(a):
  i=bisect.bisect_right(ks,a)-1;return f'{lab[ks[i]]}+{a-ks[i]:x}'
i=j=0x400;END=len(r)-0x800;N=32;n=0
def sc(i,j,N=N): return sum(r[i+2*k:i+2*k+2]==b[j+2*k:j+2*k+2] for k in range(N))
while i<END and n<int(sys.argv[1]):
  if r[i:i+64]==b[j:j+64]: i+=64;j+=64;continue
  if r[i:i+2]==b[j:j+2]: i+=2;j+=2;continue
  here=sc(i+2,j+2)
  if here>=22: i+=2;j+=2;continue
  # candidate shifts, scored over a long window
  c=[(sc(i+max(d,0),j+max(-d,0),64),-abs(d),d) for d in range(-512,514,2)]
  s,_,d=max(c); h0=sc(i+2,j+2,64)
  if s>h0+8 and s>30:
    print(f'rom {i:06x} src {j:06x} {L(j)} {"ROM has +" if d>0 else "ROM lacks "}{abs(d)} (score {s} vs {h0}) src {b[j:j+20].hex()} rom {r[i:i+20].hex()}');n+=1
    i+=max(d,0);j+=max(-d,0)
  else: i+=2;j+=2
print('end',hex(i),hex(j),'offset',i-j)
