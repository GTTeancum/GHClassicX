"""draws a guitar's triangles: soft light, a highlight, smooth picture sampling, 2x smoothed"""
import numpy as np
from PIL import Image
def view(P,N,UV,F,tex,size,centre,span,yaw=0,pitch=0,back=False,gloss=None,lines=(),bg=(58,60,64),ss=2):
    W,H=size[0]*ss,size[1]*ss; a=np.radians(yaw+(180 if back else 0)); b=np.radians(pitch)
    # guitar: x across, y out of its face, z along the neck -> right, up, near
    R=np.array([[-np.cos(a),np.sin(a),0],[0,0,1],[np.sin(a),np.cos(a),0]]); X=np.array([[1,0,0],[0,np.cos(b),-np.sin(b)],[0,np.sin(b),np.cos(b)]]); R=X@R
    k=H/span; c=np.asarray(centre,float); Q=(P-c)@R.T; M=N@R.T; M/=np.maximum(np.linalg.norm(M,axis=1,keepdims=True),1e-9)
    sx=W/2+Q[:,0]*k; sy=H/2-Q[:,1]*k; sz=Q[:,2]; img=np.zeros((H,W,3),'f4'); img[:]=np.array(bg)/255; g=np.linspace(1.15,.7,H)[:,None,None]; img*=g; zb=np.full((H,W),-1e9)
    T=tex.shape[0]; L=np.array([-.35,.55,.76]); L/=np.linalg.norm(L); h=L+np.array([0,0,1]); h/=np.linalg.norm(h); L2=np.array([.6,-.1,.79]); L2/=np.linalg.norm(L2)
    for t in F:
        x,y,z=sx[t],sy[t],sz[t]; D=(y[1]-y[2])*(x[0]-x[2])+(x[2]-x[1])*(y[0]-y[2])
        if abs(D)<1e-9: continue
        x0,x1=int(max(x.min(),0)),int(min(x.max()+1,W-1)); y0,y1=int(max(y.min(),0)),int(min(y.max()+1,H-1))
        if x0>x1 or y0>y1: continue
        gx,gy=np.meshgrid(np.arange(x0,x1+1),np.arange(y0,y1+1)); u=((y[1]-y[2])*(gx-x[2])+(x[2]-x[1])*(gy-y[2]))/D; v=((y[2]-y[0])*(gx-x[2])+(x[0]-x[2])*(gy-y[2]))/D; w=1-u-v; d=u*z[0]+v*z[1]+w*z[2]
        ok=(u>=-1e-4)&(v>=-1e-4)&(w>=-1e-4)&(d>zb[gy,gx])
        if not ok.any(): continue
        B=np.stack([u[ok],v[ok],w[ok]],1); uv=(B@UV[t])%1*T-.5; i=np.floor(uv).astype(int); f=(uv-i); i0,j0=i[:,0]%T,i[:,1]%T; i1,j1=(i0+1)%T,(j0+1)%T; fx,fy=f[:,:1],f[:,1:]
        col=(tex[j0,i0]*(1-fx)+tex[j0,i1]*fx)*(1-fy)+(tex[j1,i0]*(1-fx)+tex[j1,i1]*fx)*fy
        n=B@M[t]; n/=np.maximum(np.linalg.norm(n,axis=1,keepdims=True),1e-9); n[n[:,2]<0]*=-1
        l=.42+.62*np.clip(n@L,0,1)+.12*np.clip(n@L2,0,1); s=.33*np.clip(n@h,0,1)**48+.10*np.clip(n@L2,0,1)**20
        yy,xx=gy[ok],gx[ok]; img[yy,xx]=col*l[:,None]+s[:,None]; zb[yy,xx]=d[ok]
    for p,q,wd in lines:
        p=(np.asarray(p,float)-c)@R.T; q=(np.asarray(q,float)-c)@R.T; n=int(np.hypot(*(p-q)[:2])*k)+2; e=np.linspace(0,1,n)[:,None]; r=p+(q-p)*e; xs=W/2+r[:,0]*k; ys=(H/2-r[:,1]*k).astype(int); r2=max(1,int(round(wd*k)))
        for o in range(r2):
            xi=(xs+o-r2/2).astype(int); g=(xi>=0)&(xi<W)&(ys>=0)&(ys<H); g[g]&=r[g,2]>zb[ys[g],xi[g]]; img[ys[g],xi[g]]=(.80,.80,.78) if o<max(1,r2/2) else (.45,.45,.44)
    im=Image.fromarray((np.clip(img,0,1)*255).astype('u1')); return im.resize(size,Image.LANCZOS)
