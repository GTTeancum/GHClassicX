"""Milo containers: read any endianness/version enough to split objects; write v24."""
import struct,zlib
MARK=b"\xad\xde\xad\xde"
def inflate(d):
    m,first,n,big=struct.unpack_from("<4I",d); o=first; out=[]
    if m not in(0xCABEDEAF,0xCBBEDEAF,0xCCBEDEAF,0xCDBEDEAF): return d
    for i in range(n):
        s,=struct.unpack_from("<I",d,16+4*i); raw=s>>24 if m==0xCDBEDEAF else 0; s&=0xffffff
        b=d[o:o+s];o+=s
        if m==0xCABEDEAF or raw: out.append(b)
        elif m==0xCBBEDEAF: out.append(zlib.decompress(b,-15))
        elif m==0xCCBEDEAF: out.append(zlib.decompress(b,31))
        else: out.append(zlib.decompress(b[4:],-15))
    return b"".join(out)
class R:
    def __init__(s,d,o=0,e="<"): s.d,s.o,s.e=d,o,e
    def u32(s): v,=struct.unpack_from(s.e+"I",s.d,s.o); s.o+=4; return v
    def i32(s): v,=struct.unpack_from(s.e+"i",s.d,s.o); s.o+=4; return v
    def u16(s): v,=struct.unpack_from(s.e+"H",s.d,s.o); s.o+=2; return v
    def u8(s): v=s.d[s.o]; s.o+=1; return v
    def f(s,n=1): v=struct.unpack_from(s.e+"%df"%n,s.d,s.o); s.o+=4*n; return v if n>1 else v[0]
    def str(s): n=s.u32(); v=s.d[s.o:s.o+n]; s.o+=n; return v.decode("latin1")
    def take(s,n): v=s.d[s.o:s.o+n]; s.o+=n; return v
class Dir: pass
def parse(d):
    raw=inflate(d); e="<" if struct.unpack_from("<I",raw)[0]<64 else ">"
    r=R(raw,0,e); x=Dir(); x.raw=raw; x.e=e; x.version=r.u32()
    if x.version>10: x.cls=r.str(); x.name=r.str(); x.hash=(r.u32(),r.u32())
    x.entries=[(r.str(),r.str()) for _ in range(r.u32())]
    if x.version==10: x.ext=[r.str() for _ in range(r.u32())]
    x.start=r.o; parts=[]; o=r.o
    # split by mark; bodies start with a small revision word
    marks=[];i=raw.find(MARK,o)
    while i>=0: marks.append(i); i=raw.find(MARK,i+4)
    want=len(x.entries)+(x.version>10)
    x.marks=len(marks); x.want=want
    segs=[];p=o
    for m in marks: segs.append(raw[p:m]); p=m+4
    x.segs=segs; x.tail=raw[p:]
    if len(marks)==want:
        x.root=segs[0] if x.version>10 else b""; x.bodies=segs[1:] if x.version>10 else segs
    return x
def pu(v): return struct.pack("<I",v)
def ps(s): s=s.encode("latin1"); return pu(len(s))+s
def write(x):
    names=[x.name]+[n for _,n in x.entries]
    size=sum(len(n)+1 for n in names); 
    head=pu(x.version)+ps(x.cls)+ps(x.name)+pu(max(x.hash[0],2*len(names)))+pu(max(x.hash[1],size))+pu(len(x.entries))+b"".join(ps(a)+ps(b) for a,b in x.entries)
    chunks=[head+x.root+MARK]+[b+MARK for b in x.bodies]
    blocks=[];cur=b""
    for c in chunks:
        cur+=c
        if len(cur)>=0x10000: blocks.append(cur);cur=b""
    if cur: blocks.append(cur)
    first=max(0x210,16+4*len(blocks))
    h=struct.pack("<4I",0xCABEDEAF,first,len(blocks),max(map(len,blocks)))+b"".join(pu(len(b)) for b in blocks)
    return h.ljust(first,b"\0")+b"".join(blocks)
