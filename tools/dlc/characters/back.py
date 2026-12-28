"""reads finished models back and poses them"""
from fit import *
import m28,clips,struct
from opened import opened
def tex(b):
    r=milo.R(b); r.take(13); w,h,bits=r.u32(),r.u32(),r.u32(); r.str(); r.take(9); hd=r.take(32); n=1<<hd[1]; w,h=struct.unpack_from('<HH',hd,7); p=np.frombuffer(r.take(4*n),'u1').reshape(-1,4).copy(); q=p.copy()
    if n==256:
        for k in range(0,256,32): q[k+8:k+16]=p[k+16:k+24]; q[k+16:k+24]=p[k+8:k+16]
        px=np.frombuffer(r.take(w*h),'u1')
    else: a=np.frombuffer(r.take(w*h//2),'u1'); px=np.stack([a&15,a>>4],1).ravel()
    i=q[px.reshape(h,w)].copy(); i[...,3]=np.minimum(i[...,3].astype(int)*2,255); return i
def load(d,clip=None,frame=0,skip=('shadow','lod1','violin')):
    x=opened(d); B=rig.bones(x); by=dict(zip([n for _,n in x.entries],x.bodies)); T={n:tex(b) for (c,n),b in zip(x.entries,x.bodies) if c=='Tex'}; M={}
    for c,n in x.entries:
        if c=='Mat': M[n]=next((t for t in T if milo.ps(t) in by[n]),None)
    W={n:B[n][2] for n in B}
    if clip is not None:
        W=clips.pose(B,clip,frame)
        for h in 'LR':
            for t,a in(('foreTwist1','foreArm'),('upperTwist1','upperArm')): W[f'bone_{h}-{t}.mesh']=W[f'bone_{h}-{a}.mesh']; two=f'bone_{h}-{t[:-1]}2.mesh'; W[two]=rig.mul(B[two][1],W[f'bone_{h}-{t}.mesh'])
    r=[]
    for c,n in x.entries:
        if c!='Mesh' or n.startswith(('bone_','spot_')) or any(k in n for k in skip): continue
        m=m28.read(by[n]); v=m.verts.astype('f8')
        if not len(m.faces): continue
        if m.bones:
            P=np.zeros((len(v),3))
            for k,(b,o) in enumerate(m.bones):
                if b: t=rig.mul(o.reshape(4,3).astype('f8'),W[b]); P+=v[:,6+k:7+k]*(v[:,:3]@t[:3]+t[3])
        else: w=rig.mul(B[n][1],W[m.parent]); P=v[:,:3]@w[:3]+w[3]
        r.append(dict(name=n,p=P,uv=v[:,10:],f=m.faces.astype(int),mat=m.mat,im=T.get(M.get(m.mat)),tint=(.625,)*3))
    return r,B
