"""twenty pounds of muscle: chest, shoulders, arms, thighs and calves; the waist, hands, head and every joint stay as they are"""
import numpy as np
st=lambda a,b,v:(lambda t:t*t*(3-2*t))(np.clip((v-a)/(b-a),0,1)); bell=lambda t,c,w:np.exp(-((t-c)/w)**2)
SEG={}
for s in 'LR':
    SEG[f'{s}-upperArm']=(f'{s}-foreArm',lambda t:.13*bell(t,.10,.30)+.15*bell(t,.52,.25)); SEG[f'{s}-foreArm']=(f'{s}-hand',lambda t:.15*bell(t,.26,.28)*(1-st(.7,.95,t)))
    SEG[f'{s}-thigh']=(f'{s}-knee',lambda t:.115*bell(t,.42,.34)*st(-.02,.2,t)); SEG[f'{s}-knee']=(f'{s}-ankle',lambda t:.13*bell(t,.28,.22))
base=lambda b:b[5:-5].replace('upperTwist1','upperArm').replace('upperTwist2','upperArm').replace('foreTwist1','foreArm').replace('foreTwist2','foreArm')
def normals(p,f):
    key=np.unique(np.round(p*500).astype(int),axis=0,return_inverse=True)[1].ravel(); n=np.cross(p[f[:,1]]-p[f[:,0]],p[f[:,2]]-p[f[:,0]]); acc=np.zeros((key.max()+1,3))
    for j in range(3): np.add.at(acc,key[f[:,j]],n)
    n=acc[key]; return n/np.maximum(np.linalg.norm(n,axis=1,keepdims=True),1e-9)
def bulk(geo,D,much=1.,skip=()):
    """much: one amount for all of him, or one each for upperArm, foreArm, thigh, knee, chest, back, sides and neck"""
    M=(lambda k:much.get(k,0.)) if isinstance(much,dict) else (lambda k:much)
    J=lambda k:D[f'bone_{k}.mesh'][3,:3]; hip,sh=J('spine1')[2],J('L-upperArm')[2]; wide=abs(J('L-upperArm')[0]); cy=J('spine3')[1]
    for k,g in geo.items():
        if k in skip: continue
        p=g['p'].astype('f8'); d=np.zeros_like(p); limb=np.zeros(len(p)); trunk=np.zeros(len(p))
        for i,(bs,ws) in enumerate(zip(g['b'],g['w'])):
            z=sum(ws) or 1
            for b,w in zip(bs,ws):
                if w<=0: continue
                n=base(b); w=w/z
                if n in SEG:
                    a,c=J(n),J(SEG[n][0]); u=c-a; l=np.linalg.norm(u); u=u/l; v=p[i]-a; t=v@u; d[i]+=M(n[2:])*w*SEG[n][1](t/l)*(v-t*u); limb[i]+=w
                elif n in('spine1','spine2','spine3','L-clavicle','R-clavicle','neck'): trunk[i]+=w
        # h: 0 at the waist, 1 at the shoulder joints
        h=(p[:,2]-hip)/(sh-hip); up=st(.38,.72,h)*(1-st(1.0,1.12,h)); a=np.abs(p[:,0]); f=st(cy-.3,cy+1.6,p[:,1])
        d[:,0]+=M('sides')*trunk*up*p[:,0]*.105*(1-st(.82,1.05,a/wide)*.8)
        d[:,1]+=trunk*up*(M('chest')*f*.80*np.exp(-((a-wide*.42)/(wide*.38))**2)*bell(h,.80,.20)-M('back')*(1-f)*.50*np.exp(-((a-wide*.5)/(wide*.45))**2)) # pecs with a line between; the back
        d[:,2]+=M('neck')*trunk*.28*bell(h,1.07,.09)*np.exp(-((a-wide*.5)/(wide*.32))**2) # the slope from neck to shoulder
        q=p+d; n=g['n']+(normals(q,g['f'])-normals(p,g['f'])); g['n']=n/np.maximum(np.linalg.norm(n,axis=1,keepdims=True),1e-9); g['p']=q
    return geo
def size(geo,D,skip=()):
    """how much of him there is between ankles and neck: slices of trunk and limbs as filled outlines"""
    from scipy.spatial import ConvexHull
    J=lambda k:D[f'bone_{k}.mesh'][3,:3]; out={}
    P=[];N=[]
    for k,g in geo.items():
        if k in skip: continue
        P.append(g['p']); N+=[base(bs[int(np.argmax(ws))]) for bs,ws in zip(g['b'],g['w'])]
    P=np.concatenate(P); N=np.array(N)
    for n,(c,_) in SEG.items():
        a,u=J(n),J(c)-J(n); l=np.linalg.norm(u); u/=l; m=N==n; v=P[m]-a; t=v@u; e1=np.cross(u,[0,1,.01]); e1/=np.linalg.norm(e1); e2=np.cross(u,e1); s=0
        for x in np.linspace(.05,.95,10):
            q=v[abs(t-x*l)<l*.11]
            if len(q)>4:
                try: s+=ConvexHull(np.c_[q@e1,q@e2]).volume*l/10
                except Exception: pass
        out[n[2:]]=out.get(n[2:],0)+s
    m=np.isin(N,['pelvis','spine1','spine2','spine3','L-clavicle','R-clavicle']); q0=P[m]; zs=np.arange(q0[:,2].min(),J('neck')[2],.8); A=[]
    for z in zs:
        q=q0[abs(q0[:,2]-z)<.7]; A.append(ConvexHull(q[:,:2]).volume if len(q)>4 else 0)
    out['trunk']=sum(A)*.8; w=J('spine1')[2]; out['waist girth']=min(ConvexHull(q[:,:2]).area for z in np.arange(w-1,w+2.5,.7) for q in [q0[abs(q0[:,2]-z)<.7]] if len(q)>4); return out

def define(geo,pics,D):
    """the muscles' edges on bare arms and calves, softly painted"""
    g=geo['body_skin']; im=pics['body_skin'].copy(); h,w=im.shape[:2]; pos=np.full((h,w,3),np.nan); who=np.full((h,w),-1); uv=g['uv']*[w,h]-.5; names=list(SEG); own=[]
    for bs,ws in zip(g['b'],g['w']): n=base(bs[int(np.argmax(ws))]); own.append(names.index(n) if n in SEG else -1)
    own=np.array(own)
    for t in g['f']:
        a,b,c=uv[t]; x0,y0=np.floor(np.minimum(np.minimum(a,b),c)).astype(int); x1,y1=np.ceil(np.maximum(np.maximum(a,b),c)).astype(int); den=(b[1]-c[1])*(a[0]-c[0])+(c[0]-b[0])*(a[1]-c[1])
        if abs(den)<1e-9: continue
        X,Y=np.meshgrid(np.arange(x0,x1+1),np.arange(y0,y1+1)); u=((b[1]-c[1])*(X-c[0])+(c[0]-b[0])*(Y-c[1]))/den; v=((c[1]-a[1])*(X-c[0])+(a[0]-c[0])*(Y-c[1]))/den; o=1-u-v; k=(u>-.05)&(v>-.05)&(o>-.05)
        pos[Y[k]%h,X[k]%w]=(u[...,None]*g['p'][t[0]]+v[...,None]*g['p'][t[1]]+o[...,None]*g['p'][t[2]])[k]; who[Y[k]%h,X[k]%w]=own[t[np.argmax(own[t])]] if own[t].max()>=0 else -1
    J=lambda k:D[f'bone_{k}.mesh'][3,:3]; shade=np.zeros((h,w)); light=np.zeros((h,w))
    for i,n in enumerate(names):
        m=(who==i)&~np.isnan(pos[...,0])
        if not m.any(): continue
        a=J(n); u=J(SEG[n][0])-a; l=np.linalg.norm(u); u/=l; v=pos[m]-a; t=v@u/l; r=v-np.outer(v@u,u); r/=np.maximum(np.linalg.norm(r,axis=1,keepdims=True),1e-6); f=np.array([0,.8,.6]) if 'Arm' in n else np.array([0,1.,0]); f=f-(f@u)*u; f/=np.linalg.norm(f); c=r@f
        if 'upperArm' in n: s=.75*bell(c,-.05,.20)*bell(t,.62,.25)+.85*bell(t-.10*abs(c),.27,.045); q=bell(c,.9,.5)*bell(t,.55,.16)+.8*bell(t,.12,.10)+.6*bell(c,-.9,.45)*bell(t,.5,.16)
        elif 'foreArm' in n: s=.6*bell(c,.1,.16)*bell(t,.35,.25)+.45*bell(t,.02,.05); q=.7*bell(t,.24,.13)*(abs(c)>.35)
        elif 'knee' in n: s=.6*bell(c,-.1,.18)*bell(t,.35,.2); q=.7*bell(c,-.9,.4)*bell(t,.28,.15)
        else: continue
        shade[m]=s; light[m]=q
    from scipy.ndimage import gaussian_filter as G
    shade,light=G(shade,1.2),G(light,1.5); o=im[...,:3].astype('f8'); o=o*(1-shade[...,None]*np.array([.24,.33,.36]))+light[...,None]*np.array([13,11,9]); im[...,:3]=np.clip(o,0,255); pics['body_skin']=im
