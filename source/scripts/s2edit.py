import os
p=os.path.expanduser('~/b/s2d2/s2.asm'); s=open(p).read()
def R(a,b,n=1):
    global s
    assert s.count(a)>=1,a
    s=s.replace(a,b,n)
R("skipChecksumCheck = 0","skipChecksumCheck = 1")
R("ErrorTrap:\n\tnop\t; delay\n\tnop\t; delay\n\tbra.s\tErrorTrap","ErrorTrap:\n\tbra.s\tErrorTrap\n\tnop\n\tbra.s\tErrorTrap")
open(p,'w').write(s)
