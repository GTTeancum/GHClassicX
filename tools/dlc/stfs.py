"""Unpack a CON/LIVE (STFS) package: stfs.py <package> <empty folder>"""
import struct,sys
from pathlib import Path
d=open(sys.argv[1],'rb').read(); out=Path(sys.argv[2]).resolve()
hdr=(struct.unpack_from(">I",d,0x340)[0]+0xfff)&~0xfff
sep=d[0x37b]; ro=sep&1            # one hash table a level, or two
fcnt=struct.unpack_from("<H",d,0x37c)[0]; ftab=int.from_bytes(d[0x37e:0x381],"little")
step=(0xab,0x718f) if ro else (0xac,0x723a)
def fix(b):
    n=b
    for lv in (170,28900):
        if b>=lv: n+=((b//lv)+(1 if lv==170 else 0))<<(0 if ro else 1) if False else 0
    # tables come before the 170 blocks they cover
    t=(b//170+1); 
    if b>=170: t+=(b//28900+1)
    if b>=28900: t+=1
    return b+t*(1 if ro else 2)
def at(b): return hdr+fix(b)*4096
def nxt(b):
    g=b//170
    # level-0 table sits right before its group
    tb=fix(g*170)-(1 if ro else 2)
    best=None
    for k in range(1 if ro else 2):
        p=hdr+(tb+k)*4096+(b%170)*24
        s=d[p+20]; n=int.from_bytes(d[p+21:p+24],"big")
        if best is None or s>=0x80: best=n if (s>=0x80 or best is None) else best
    return best
def chain(b,count):
    r=[]
    while len(r)<count and b!=0xffffff: r.append(b); b=nxt(b)
    return r
print(d[:4],"header",hex(hdr),"readonly",ro,"table",ftab,fcnt)
ents=[]
for b in chain(ftab,fcnt):
    t=d[at(b):at(b)+4096]
    for i in range(0,4096,64):
        e=t[i:i+64]
        if not e[0]: continue
        fl=e[40]; ents.append((e[:fl&63].decode("latin1"),fl,int.from_bytes(e[41:44],"little"),int.from_bytes(e[47:50],"little"),*struct.unpack_from(">hI",e,50)))
for n,fl,cnt,st,par,size in ents:
    p=n;q=par
    while q>=0: p=ents[q][0]+"/"+p;q=ents[q][4]
    t=(out/p).resolve()
    if not t.is_relative_to(out): sys.exit("path leaves the folder: "+p)
    if fl&0x80: t.mkdir(parents=True,exist_ok=True);continue
    bl=list(range(st,st+cnt)) if fl&0x40 else chain(st,cnt)
    data=b"".join(d[at(b):at(b)+4096] for b in bl)[:size]
    t.parent.mkdir(parents=True,exist_ok=True); t.write_bytes(data); print(p,size,len(data),"contig" if fl&0x40 else "chained",data[:4])
