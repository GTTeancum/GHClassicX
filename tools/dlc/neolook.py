"""Band Hero's own people as they are on its disc, drawn front and back, arms let down: neolook.py <out folder> <character> ..."""
import os,sys,numpy as np
import neo,ngc,neochar as nc
from PIL import Image
def person(n):
    R=ngc.skeleton(neo.disc('d_bh').pak(f'pak/skeletons/skeleton_gh_rocker_{n.split("_")[0]}_1.pak.ps2')['.ske']); P=neo.disc('d_bh').pak(f'pak/car/characters/{n}.pak.ps2'); T=neo.pictures(P['.stex']); at=[np.linalg.inv(m) for m in R[4]]; side=np.zeros(len(R[0]),int)
    for i in range(len(side)):
        j=i
        while j>=0:
            if R[0][j] in('Bone_Bicep_L','Bone_Bicep_R'): side[i]=1 if R[0][j].endswith('L') else 2; break
            j=R[1][j]
    T[0]=np.full((8,8,4),(70,70,70,128),'u1'); L=[];pages=[];keys=list(T) # 0: a part without a picture
    for k in keys: im=T[k]; pages.append((im.reshape(-1,4),np.arange(im.shape[0]*im.shape[1]).reshape(im.shape[:2])))
    for mat,tex,m in neo.skins(P['.skin']):
        p,v,b,w=(np.array(m[k],float) for k in 'pnbw'); b=b.astype(int); p0,v0=p.copy(),v.copy()
        for s,name in((1,'Bone_Bicep_L'),(2,'Bone_Bicep_R')):
            o=at[R[0].index(name)][3,:3]; h=at[R[0].index(name.replace('Bicep','Palm'))][3,:3]-o; f=1 if h[0]>0 else -1; a=-f*(np.radians(72)-np.arctan2(-h[1],abs(h[0]))); M=np.array([[np.cos(a),np.sin(a),0],[-np.sin(a),np.cos(a),0],[0,0,1]]); k=(w*(side[b]==s)*(w>0)).sum(1)[:,None]
            p=p+k*((p0-o)@M+o-p0); v=v+k*(v0@M-v0)
        u=np.array(m['uv'],float); u=np.where(u>8,u-16,u); t=np.array(m['t']).reshape(-1,3); tu=u[t]; tu=tu-np.floor(tu.min(1,keepdims=True)+1e-3); L.append(dict(p=p,n=v/np.maximum(np.linalg.norm(v,axis=1,keepdims=True),1e-6),t=t,tu=tu,page=keys.index(tex),mat=0))
    return L,pages
def draw(n,out):
    L,pages=person(n); q=np.concatenate([m['p'] for m in L]); lo,hi=q.min(0),q.max(0); W,H=840,1440; span=max((hi-lo)[1]*1.06,2.0); l=np.array([-.45,.5,.74]); l/=np.linalg.norm(l); o=Image.new('RGB',(W,H//2))
    for i,yaw in enumerate((-18,160)):
        a,v,d,_=nc.look(L,pages,W,H,np.array([0,(lo[1]+hi[1])/2,0]),span,yaw); g=np.linspace(.30,.16,H)[:,None,None]; c=np.where(d[...,None]<-1e8,g,np.clip(a*(.62+.62*np.clip(v@l,0,1))[...,None]*1.35,0,1)); o.paste(Image.fromarray((c*255).astype('u1')).resize((W//2,H//2),Image.LANCZOS),(i*W//2,0))
    o.save(f'{out}/{n}.png'); print(n,sum(len(m['t']) for m in L),'triangles',round(float((hi-lo)[1]),2),'m',flush=True)
if __name__=='__main__':
    for n in sys.argv[2:]:
        try: draw(n,sys.argv[1])
        except Exception as e: print(n,'FAILED',repr(e),flush=True)
