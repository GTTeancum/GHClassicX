"""A character as GH2 has them, on a skeleton of its own size: fit(donor) -> (geo with GH2 bone names, pics, bones as rig.bones gives them)"""
import sys,os,pickle,numpy as np
from who import *
import gh2,milo,rig
from bulk import bulk,define
HEAD,NECK=look.HEAD,look.NECK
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
TORSO=('pelvis','spine1','spine2','spine3','neck','L-clavicle','R-clavicle')
def fit(donor):
    """His own skeleton: every joint stays where his body has it, with the donor's axes and, in arms, legs and fingers, the donor's way of standing.
    Nothing is stretched to the donor's size; the donor's moves are fitted to him by the game ("base_character", port/moves.c)."""
    geo,pics,bones=pickle.load(open(OUT+'char.pkl','rb')); D={n:np.asarray(w) for n,_,w in bones}; define(geo,pics,D); geo=bulk(geo,D,look.MUSCLE,('hat','hair','head_skin','mouth','eyes','eyebrows','patch','goatee')); B=rig.bones(donor); M={}
    F=lambda k:f'bone_{k}.mesh'
    H0=D[F('head')][3,:3]; top=lambda p:(p-H0)*HEAD+H0 # all of the head, as it was sculpted
    FACE={F('head'),F('jaw'),F('L-upperlid'),F('R-upperlid'),F('L-brow1'),F('R-brow1'),'eye-L.mesh','eye-R.mesh',F('hair01'),F('hair02'),F('hair03'),F('bangL'),F('bangR')}
    one=lambda k:k.replace('upperTwist1','upperArm').replace('upperTwist2','upperArm').replace('foreTwist1','foreArm').replace('foreTwist2','foreArm').replace('neckTwist','neck')
    at={F('pelvis'):D[F('pelvis')][3,:3]}; way={} # where each joint is; what takes a point of his body to where it stands
    def stand(k):
        """the turn that takes his bone's direction to the donor's, about the joint"""
        if k in way: return way[k]
        n=F(k); up=B[n][0][5:-5] if B[n][0] else ''
        if n not in at: A,t=stand(up); at[n]=D[n][3,:3]@A+t
        c=CHILD.get(k)
        if k in TORSO or k=='head' or k[2:] in('ankle','toe'): A=np.eye(3) # upright, and the feet flat, as both are
        elif c:
            x=D[F(c)][3,:3]-D[n][3,:3]; y=B[F(c)][2][3]-B[n][2][3]; x=x/np.linalg.norm(x); y=y/np.linalg.norm(y)
            R=np.linalg.inv(D[n][:3,:3])@B[n][2][:3]; q=x@R; w_=np.cross(q,y); co=q@y; K=np.array([[0,w_[2],-w_[1]],[-w_[2],0,w_[0]],[w_[1],-w_[0],0]]); A=R@(np.eye(3)+K+K@K/(1+co))
        else: A=np.linalg.inv(D[n][:3,:3])@B[n][2][:3]
        way[k]=(A,at[n]-D[n][3,:3]@A); return way[k]
    for n in D:
        try: g=gname(n,B)
        except AssertionError: continue
        if g in FACE: M[n]=(g,np.eye(3)*HEAD,H0-H0*HEAD); continue
        k=one(n[5:-5])
        if g in B and F(k) in B and F(k) in D: M[n]=(g,*stand(k))
    stand('head'); assert np.allclose(at[F('head')],H0)
    if NECK!=1: # thicker or thinner about its own line
        a=D[F('neck')][3,:3]; u=H0-a; u=u/np.linalg.norm(u); A=np.eye(3)*NECK+(1-NECK)*np.outer(u,u)
        for n,(g,_,_) in list(M.items()):
            if g==F('neck'): M[n]=(g,A,a-a@A)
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
    at[F('jaw')]=top(D[F('jaw')][3,:3])
    long=lambda s,a,b:np.linalg.norm(at[F(f'{s}-{b}')]-at[F(f'{s}-{a}')])/np.linalg.norm(B[F(f'{s}-{b}')][1][3])
    for s in 'LR':
        at[F(s+'-upperlid')]=at[f'eye-{s}.mesh']=top(D[F(s+'-eye')][3,:3]); at[F(s+'-brow1')]=top(D[F(s+'-brow2')][3,:3]); at[F('bang'+s)]=top(D[F(look.BANG%s)][3,:3])
    at[F('hair01')]=top(D[F(look.BACK)][3,:3])
    new={}
    def get(n):
        if n in new: return new[n][2]
        p,l=B[n][:2]; up=get(p) if p in B else None; l=l.copy(); w=rig.mul(l,up) if up is not None else l
        t=n[7:-5]
        if n in at: w=np.r_[B[n][2][:3],[at[n]]]; l=rig.mul(w,rig.inv(up)) if up is not None else w
        elif t in('upperTwist1','upperTwist2','foreTwist1','foreTwist2'): # what shares out a limb's turning lies along it as the donor's does
            side=n[5]; k=dict(upperTwist1=('clavicle','upperArm'),upperTwist2=('upperArm','foreArm'),foreTwist1=('upperArm','foreArm'),foreTwist2=('foreArm','hand'))[t]; l[3]=l[3]*long(side,*k); w=rig.mul(l,up)
        new[n]=(p,l,w); return w
    for n in B: get(n)
    for k in at: assert np.allclose(new[k][2][3],at[k]),k+' is not where his body has it'
    for a,c in CHILD.items(): # his own lengths, none of the donor's
        x,y=(np.linalg.norm(q[F(c)][3,:3]-q[F(a)][3,:3]) for q in(D,{n:np.c_[w,[0,0,0,1]] for n,(_,_,w) in new.items()})); assert abs(x-y)<.02,(a,c,x,y)
    if lost: print('no place for',lost)
    return out,pics,new
