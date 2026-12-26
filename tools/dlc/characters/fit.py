"""A character on a GH2 guitarist's joints: fit(donor) -> (geo with GH2 bone names, pics, bones as rig.bones gives them)"""
import sys,os,pickle,numpy as np
from who import *
import gh2,milo,rig
from bulk import bulk,define
HEAD,NECK,DOWN=look.HEAD,look.NECK,look.DOWN; THICK=1.0
def gname(n,B):
    """the GH2 bone that does what this one of Rock Band's does"""
    k=n.replace('bone_','').replace('.mesh',''); s='L' if k.startswith('L-') or 'left' in k or '-L' in k else 'R'
    if n in B and 'brow' not in k and 'cheek' not in k: return n
    t=None
    if k.startswith('hair-'): t=('bangL' if s=='L' else 'bangR') if look.bang(k) else 'hair0'+k[-1] if 'back' in k else 'head'
    elif k.endswith('-eye'): return f'eye-{s}.mesh'
    elif k.endswith('-lid'): t=s+'-upperlid'
    elif 'jaw' in k or 'lowlip' in k or 'chin' in k or 'tongue' in k or 'facehair' in k or 'lowerteeth' in k: t='jaw'
    elif 'brow1' in k or 'brow2' in k or 'brow3' in k: t=s+'-brow1'
    elif 'neck' in k: t='neck'
    else: t='head'
    r=f'bone_{t}.mesh'; assert r in B,(n,r); return r
CHILD={'pelvis':'spine1','spine1':'spine2','spine2':'spine3','spine3':'neck','neck':'head'}
for s in 'LR':
    CHILD.update({f'{s}-clavicle':f'{s}-upperArm',f'{s}-upperArm':f'{s}-foreArm',f'{s}-foreArm':f'{s}-hand',f'{s}-hand':f'{s}-middlefinger01',f'{s}-thigh':f'{s}-knee',f'{s}-knee':f'{s}-ankle',f'{s}-ankle':f'{s}-toe'})
    for f in('thumb','index','middlefinger','ringfinger','pinky'):
        for i in(1,2): CHILD[f'{s}-{f}0{i}']=f'{s}-{f}0{i+1}'
def fit(donor):
    geo,pics,bones=pickle.load(open(OUT+'char.pkl','rb')); D={n:np.asarray(w) for n,_,w in bones}; define(geo,pics,D); geo=bulk(geo,D,look.MUSCLE,('hat','hair','head_skin','mouth','eyes','eyebrows','patch','goatee')); B=rig.bones(donor); M={}
    F=lambda k:f'bone_{k}.mesh'
    face=lambda n:gname(n,B) in FACE
    H0,H1=D[F('head')][3,:3],B[F('head')][2][3]+DOWN
    top=lambda p:(p-H0)*HEAD+H1 # all of the head, as it was sculpted
    FACE={F('head'),F('jaw'),F('L-upperlid'),F('R-upperlid'),F('L-brow1'),F('R-brow1'),'eye-L.mesh','eye-R.mesh',F('hair01'),F('hair02'),F('hair03'),F('bangL'),F('bangR')}
    for n,w in D.items():
        g=None
        try: g=gname(n,B)
        except AssertionError: continue
        if g in FACE: M[n]=(g,np.eye(3)*HEAD,H1-H0*HEAD); continue
        if g not in B: continue
        k=n[5:-5]; base=k.replace('upperTwist1','upperArm').replace('upperTwist2','upperArm').replace('foreTwist1','foreArm').replace('foreTwist2','foreArm').replace('neckTwist','neck'); a=F(base)
        if a not in B or a not in D: continue
        ds,gs=D[a][:3,:3],B[a][2][:3]; c=CHILD.get(base); long=1.
        if c is None and base[-1]=='3' and base[:-1]+'2' in CHILD: p=F(base[:-1]+'2'); q=F(base); long=np.linalg.norm(B[q][2][3]-B[p][2][3])/np.linalg.norm(D[q][3,:3]-D[p][3,:3])
        thick=1.0 if any(f in base for f in('thumb','index','finger','pinky','hand','neck')) else THICK
        if base=='neck': thick=NECK
        if c:
            u=D[F(c)][3,:3]-D[a][3,:3]; v=(H1 if c=='head' else B[F(c)][2][3])-B[a][2][3]; long=np.linalg.norm(v)/np.linalg.norm(u); e=ds@u/np.linalg.norm(u)
            # its length along the way to the next joint; that way turned to be GH2's own
            R=np.linalg.inv(ds)@gs; x=(u/np.linalg.norm(u))@R; y=v/np.linalg.norm(v); w_=np.cross(x,y); co=x@y; K=np.array([[0,w_[2],-w_[1]],[-w_[2],0,w_[0]],[w_[1],-w_[0],0]]); R=R@(np.eye(3)+K+K@K/(1+co)); 
            a_=u/np.linalg.norm(u); L=np.eye(3)*thick+(long-thick)*np.outer(a_,a_); A=L@R
        else: A=np.eye(3)*max(thick,1)*1.; A=A@np.linalg.inv(ds)@gs; A*= long if base[-1]=='3' and base[0] in'LR' else 1
        M[n]=(g,A,B[a][2][3]-D[a][3,:3]@A)
    for k in('toe','ankle'): # feet stay flat on the floor
        for s in 'LR':
            n=F(f'{s}-{k}'); g,_,_=M[n]; q=np.diag([THICK]*3); t=B[F(s+'-ankle')][2][3]-D[F(s+'-ankle')][3,:3]@q; t[2]=0; M[n]=(g,q,t)
    out={}; lost=set()
    for k,g in geo.items():
        P=np.zeros_like(g['p']); N=np.zeros_like(P); W=[]
        for i,(bs,ws) in enumerate(zip(g['b'],g['w'])):
            d={}
            for b,w in zip(bs,ws):
                if w<=0: continue
                if b not in M: lost.add(b); continue
                m,A,t=M[b]; P[i]+=w*(g['p'][i]@A+t); N[i]+=w*(g['n'][i]@np.linalg.inv(A).T); d[m]=d.get(m,0)+w
            z=sum(d.values()); P[i]/=z; W.append({a:v/z for a,v in d.items()})
        out[k]=dict(p=P,n=N/np.maximum(np.linalg.norm(N,axis=1,keepdims=True),1e-9),uv=g['uv'],f=g['f'],W=W)
    # GH2's own face bones go where his face has them, turned as they were
    at={F('jaw'):top(D[F('jaw')][3,:3])}
    for s in 'LR':
        at[F(s+'-upperlid')]=at[f'eye-{s}.mesh']=top(D[F(s+'-eye')][3,:3]); at[F(s+'-brow1')]=top(D[F(s+'-brow2')][3,:3]); at[F('bang'+s)]=top(D[F(look.BANG%s)][3,:3])
    at[F('hair01')]=top(D[F(look.BACK)][3,:3])
    new={}
    def get(n):
        if n in new: return new[n][2]
        p,l=B[n][:2]; up=get(p) if p in B else None; l=l.copy(); w=rig.mul(l,up) if up is not None else l
        if n in at: w=np.r_[B[n][2][:3],[at[n]]]; l=rig.mul(w,rig.inv(up))
        new[n]=(p,l,w); return w
    for n in B: get(n)
    if lost: print('no place for',lost)
    return out,pics,new
