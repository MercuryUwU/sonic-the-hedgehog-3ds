import os
p='/root/b/s2d2/s2.constants.asm'; s=open(p).read()
def R(a,b):
    global s
    assert s.count(a)==1,(s.count(a),a); s=s.replace(a,b)
i=s.index("\t\t\t\tds.b\t$10\t; $FFFFFF60-$FFFFFF6F"); j=s.index("LevSel_HoldTimer:")
s=s[:i]+s[j:]
R("\t\t\t\tds.b\t6\t; $FFFFFF9A-$FFFFFF9F ; seems unused\n","Player_mode:\t\t\tds.w\t1\nPlayer_option:\t\t\tds.w\t1\nTwo_player_items:\t\tds.w\t1\n")
R("CrossResetRAM_End:\n","CrossResetRAM_End:\n\t\t\t\tds.b\t$20\t; Sonic Compilation's own\n")
open(p,'w').write(s)
p='/root/b/s2d2/s2.asm'; s=open(p).read()
R("    if skipChecksumCheck=0	; checksum code","\tmove.l\t#'SEGA',($FFFFE4).l\n    if skipChecksumCheck=0	; checksum code")
open(p,'w').write(s)
