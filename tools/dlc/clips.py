"""GH2's CharClipSamples read and written."""
import os,sys;HERE=os.path.dirname(os.path.abspath(__file__)).replace("\\","/")+"/";WORK=os.environ["DLC_WORK"].replace("\\","/").rstrip("/")+"/" # the folder with what was taken off the discs, and where what is made goes
import sys;sys.path.insert(0,HERE)
import milo,struct,numpy as np
from milo import ps,pu
class C: pass
def wide(ch,comp): k=ch.rsplit('.',1)[1]; return 12 if k in('pos','scale') else (16 if k=='quat' else 4)//(2 if comp else 1)
def read(b):
    r=milo.R(b); c=C(); c.rev=r.u32(); c.head=r.take(13); c.start,c.end,c.rate=r.f(3); c.flags=r.u32(); c.mid=r.take(13); c.trans=[]
    for _ in range(r.u32()): n=r.str(); k=r.u32(); c.trans.append((n,[tuple(r.f(2)) for _ in range(k)]))
    a=r.o; r.str(); r.str(); c.ev=[]
    for _ in range(r.u32()): r.f(); c.ev.append(r.str())
    c.events=b[a:r.o]; c.sets=[]
    for _ in range(3 if c.rev>=8 else 2):
        s=C(); s.ch=[r.str() for _ in range(r.u32())]; s.offs=[r.u32() for _ in range(10)] if c.rev>=10 else None; s.comp=r.u32(); s.n=r.u32(); 
        if c.rev<10: s.comp,s.n=s.n,s.comp
        c.sets.append(s)
    for s in c.sets: w=sum(wide(q,s.comp) for q in s.ch); s.data=r.take(w*s.n)
    c.left=len(b)-r.o; c.tail=b[r.o:]; return c
def value(s,ch,i):
    o=0
    for q in s.ch:
        if q==ch: break
        o+=wide(q,s.comp)
    else: return None
    w=sum(wide(q,s.comp) for q in s.ch); b=s.data[i*w+o:i*w+o+wide(ch,s.comp)]; k=ch.rsplit('.',1)[1]
    if k in('pos','scale'): return np.frombuffer(b,'<f4').astype(float)
    if s.comp: v=np.frombuffer(b,'<i2').astype(float)/32767; return v if k=='quat' else v
    return np.frombuffer(b,'<f4').astype(float)
import rig
ANGLE=20. # what a turn in small numbers is a part of
def turn(q): # GH2's quat as rows
    x,y,z,w=q; return np.array([[1-2*(y*y+z*z),2*(x*y+z*w),2*(x*z-y*w)],[2*(x*y-z*w),1-2*(x*x+z*z),2*(y*z+x*w)],[2*(x*z+y*w),2*(y*z-x*w),1-2*(x*x+y*y)]])
def pose(b,c,i,angle=None,flip=False):
    """a rig's bones, posed by a clip"""
    angle=angle or ANGLE; L={n:v[1].copy() for n,v in b.items()}
    for s in c.sets[:2]:
        if not s.n: continue
        for ch in s.ch:
            n,k=ch.rsplit('.',1); n+='.mesh'
            if n not in L: continue
            v=value(s,ch,min(i,s.n-1))
            if k=='pos': L[n][3]=v
            elif k=='quat': m=turn(v/np.linalg.norm(v)); L[n][:3]=m.T if flip else m
            else: a=v[0]*angle; L[n][:3]=np.array([[np.cos(a),np.sin(a),0],[-np.sin(a),np.cos(a),0],[0,0,1]])
    W={}
    def w(n):
        if n not in W: W[n]=rig.mul(L[n],w(b[n][0])) if b[n][0] in L else L[n]
        return W[n]
    return {n:w(n) for n in L}
