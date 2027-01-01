"""Reads Neversoft PS2 .qb data (not its scripts' code) into Python values. Names are CRCs; N has those that are known."""
import struct,re
import zlib
crc=lambda s: zlib.crc32(s.lower().replace("/","\\").encode())^0xffffffff
N={}
def learn(words):
    for w in words: N.setdefault(crc(w),w)
nm=lambda k:N.get(k,f'#{k:08x}')
class Q:
    def __init__(s,d): s.d=d
    def u(s,o): return struct.unpack_from('<I',s.d,o)[0]
    def val(s,t,o): # the value of type t held in the word at o
        d=s.d; v=s.u(o)
        if t==1: return struct.unpack_from('<i',d,o)[0]
        if t==2: return round(struct.unpack_from('<f',d,o)[0],4)
        if t==3: return d[v:d.index(b'\0',v)].decode('latin1')
        if t==4:
            e=v
            while d[e:e+2]!=b'\0\0': e+=2
            return d[v:e].decode('utf-16le','replace')
        if t in(5,6): return tuple(round(x,4) for x in struct.unpack_from('<%df'%(t-3),d,v+4))
        if t==10: return s.struct(v)
        if t==12: return s.array(v)
        if t in(13,26,27,28): return '$'+nm(v)
        return ('?',t,v)
    def struct(s,o):
        out={}; p=s.u(o+4); k=0
        while p and k<4000:
            h=s.u(p); t=((h>>8)&255)>>1 if not h>>16 else (h>>16)&127
            key=nm(s.u(p+4)) if s.u(p+4) else ''
            if t in(1,2,3,4,5,6,10,12,13,26,27,28): v=s.val(t,p+8)
            else: v=('?',hex(h))
            if key in out or key=='': out.setdefault('flags',[]).append((key,v)) if key else out.setdefault('flags',[]).append(v)
            else: out[key]=v
            p=s.u(p+12); k+=1
        return out
    def array(s,o):
        h=s.u(o); t=(h>>16)&255
        if t==0: return []
        n=s.u(o+4); 
        if n==0: return []
        at=s.u(o+8) if n>1 else o+8
        return [s.val(t,at+4*i) for i in range(n)]
    def items(s):
        if len(s.d)<48: return
        own=s.u(28+8)
        for o in range(28,len(s.d)-19,4):
            h=s.u(o)
            if h&0xff00ffff!=0x400 or s.u(o+8)!=own: continue
            t=h>>16; name=nm(s.u(o+4))
            if t==7: yield (t,name,None); continue
            try: yield (t,name,s.val(t,o+12))
            except Exception as e: yield (t,name,('ERR',repr(e)))
