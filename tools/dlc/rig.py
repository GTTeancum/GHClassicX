"""A GH2 character's bones: name -> (parent, local 4x3, world 4x3), worlds worked out down the tree."""
import os,sys;HERE=os.path.dirname(os.path.abspath(__file__)).replace("\\","/")+"/";WORK=os.environ["DLC_WORK"].replace("\\","/").rstrip("/")+"/" # the folder with what was taken off the discs, and where what is made goes
import sys;sys.path.insert(0,HERE)
import milo,struct,numpy as np
def transform(b,cls):
    o=4 if cls!='Trans' else 0
    r=milo.R(b)
    if cls=='Mesh': r.take(13)
    elif cls=='Trans': pass
    v=r.u32()
    if v!=9: return None
    if cls=='Trans': r.take(9)
    l=np.array(r.f(12),'f8').reshape(4,3); w=np.array(r.f(12),'f8').reshape(4,3); c=r.u32(); t=r.str(); k=r.u8(); p=r.str(); return p,l,c,t
def mul(a,b): # a then b
    return np.r_[a[:3]@b[:3],a[3:]@b[:3]+b[3:]]
def inv(a): i=np.linalg.inv(a[:3]); return np.r_[i,-a[3:]@i]
def bones(x):
    o={}
    for (c,n),b in zip(x.entries,x.bodies):
        if c in('Trans','Mesh'):
            try: t=transform(b,c)
            except Exception: t=None
            if t: o[n]=t
    w={}
    def world(n):
        if n not in w: p,l,*_=o[n]; w[n]=mul(l,world(p)) if p in o else l
        return w[n]
    return {n:(o[n][0],o[n][1],world(n),*o[n][2:]) for n in o}
