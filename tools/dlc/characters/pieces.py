"""RB2 Wii character pieces: meshes with weights, bones and pictures."""
import sys,os,struct,glob
from who import *
import milo,rbg,numpy as np
X=WORK+'rb2/parts/char/'
def cmpr(d,w,h):
    n=w*h//16; a=np.frombuffer(d,'>u2',n*4).reshape(n,4); c=a[:,:2].astype(int); bits=a[:,2].astype('u4')<<16|a[:,3]
    e=lambda v:np.stack([(v>>11)*255//31,(v>>5&63)*255//63,(v&31)*255//31,0*v+255],-1)
    p0,p1=e(c[:,0]),e(c[:,1]); g=(c[:,0]>c[:,1])[:,None]
    p=np.stack([p0,p1,np.where(g,(2*p0+p1)//3,(p0+p1)//2),np.where(g,(p0+2*p1)//3,0)],1)
    i=(bits[:,None]>>(30-2*np.arange(16,dtype='u4')))&3; t=p[np.arange(n)[:,None],i].reshape(n,4,4,4)
    t=t.reshape(h//8,w//8,2,2,4,4,4).transpose(0,2,4,1,3,5,6); return t.reshape(h,w,4).astype('u1')
def tex(b):
    """(name, rgba) of a Tex body, the second picture's green as its alpha"""
    r=milo.R(b); r.take(17); r.u32(); r.u32(); r.u32(); name=r.str(); r.take(8)
    i=b.find(b'\x02\x04\x48\0\0\0',r.o-8)
    if i<0: return name,None
    mips=b[i+6]; w,h,bpl=struct.unpack_from('<3H',b,i+7); extra=b[i+13]; o=i+32
    if w<16 or h<16 or o+w*h//2>len(b): return name,None
    im=cmpr(b[o:],w,h); size=sum(max(w>>k,8)*max(h>>k,8)//2 for k in range(mips+1)); left=len(b)-o-size
    # the second picture, where there is one, is shine and not see-through: the cut-outs are in the first
    return name,im
def okmesh(b):
    try: m=rbg.mesh(b); return m if m.left==0 else None
    except Exception: return None
def okspot(b):
    try:
        if b[:4]!=b'\x09\0\0\0' or len(b)<117: return None
        n,=struct.unpack_from('<I',b,113+4*0) if 0 else (0,)
        r=milo.R(b); r.take(17); l=np.array(r.f(12),'f4'); w=np.array(r.f(12),'f4'); r.u32(); r.str(); r.u8(); p=r.str()
        return (l,w,p) if r.o==len(b) else None
    except Exception: return None
def load(f):
    """entries matched to their segments in order, nested files' segments passed over"""
    x=milo.parse(open(X+f,'rb').read()); E=x.entries; G=x.segs; ms={}; ts={}; tr={}
    # longest run of agreement: dynamic matching on what can be recognised
    kinds=[]
    for b in G:
        m=okmesh(b); s=None if m else okspot(b); kinds.append(('Mesh',m) if m else ('Trans',s) if s else ('Tex',b) if b[:4]==b'\x0a\0\0\0' and b.find(b'\x02\x04\x48\0\0\0')>0 or b[:4]==b'\x0a\0\0\0' else ('',None))
    n,g=len(E),len(G); extra=g-n
    def good(i,j):
        c,k=E[i]; t,v=kinds[j]
        if c=='Mesh': return 3 if t=='Mesh' and v.owner==k else -3
        if c=='Trans': return 1 if t=='Trans' else -3
        if c=='Tex': return 1 if t=='Tex' else -3
        return 0 if t in('',) else -2
    INF=-10**9; W=extra+1; best=np.full((n+1,W),INF); back=np.zeros((n+1,W),int); best[0,:]=0
    for i in range(n):
        run,at=INF,0
        for s in range(W):
            if best[i,s]>run: run,at=best[i,s],s
            best[i+1,s]=run+good(i,i+s); back[i+1,s]=at
    s=int(best[n].argmax()); x.score=int(best[n].max())
    for i in range(n,0,-1):
        c,k=E[i-1]; j=i-1+s; t,v=kinds[j]
        if c==t=='Mesh': ms[k]=v
        elif c==t=='Trans': tr[k]=v
        elif c==t=='Tex': ts[k]=tex(v)
        s=int(back[i,s])
    x.lost=[e for e in E if e[0] in('Mesh','Trans','Tex') and e[1] not in ms and e[1] not in tr and e[1] not in ts]
    return x,ms,ts,tr
