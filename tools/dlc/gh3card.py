"""Judy's and Xavier's cards for the menus' column of portraits, inked from their own heads on the paper of GH2's "not yet" card: 64 by 128, 16 inks.
gh3card.py judy|xavier [picture to look at]"""
import os,sys,struct,numpy as np
HERE=os.path.dirname(os.path.abspath(__file__)).replace('\\','/')+'/'; WORK=os.environ['DLC_WORK'].replace('\\','/').rstrip('/')+'/'; sys.path.insert(0,HERE)
import gh2,milo,m28
from PIL import Image,ImageDraw,ImageFilter
from scipy.ndimage import gaussian_filter as G,binary_dilation as grow,median_filter,label
who=sys.argv[1]; AT=WORK+f'pack_gh3/characters/{who}1/'
def scene():
    x=milo.parse(open(AT+'menu.milo','rb').read()); P=[];N=[];U=[];F=[];o=0
    for (c,n),b in zip(x.entries,x.bodies):
        if c=='Tex': T=b
        if c!='Mesh' or not n.startswith(who+'.'): continue
        m=m28.read(b); P.append(m.verts[:,:3]);N.append(m.verts[:,3:6]);U.append(m.verts[:,10:12]);F.append(m.faces+o);o+=len(m.verts)
    i=len(T)-1024-512*512; pal=np.frombuffer(T[i:i+1024],'u1').reshape(256,4); k=np.arange(256); k=(k&~0x18)|((k&8)<<1)|((k&16)>>1)
    return (*map(np.concatenate,(P,N,U,F)),(pal[k][np.frombuffer(T[i+1024:],'u1').reshape(512,512)][:,:,:3]/255.).astype('f4'))
def passes(P,N,U,F,tex,W,H,c,span,yaw,pitch,roll):
    """colour, normal, depth and place in the picture, of each dot"""
    a,b,g=np.radians([yaw,pitch,roll]); R=np.array([[-np.cos(a),np.sin(a),0],[0,0,1],[np.sin(a),np.cos(a),0]]); X=np.array([[1,0,0],[0,np.cos(b),-np.sin(b)],[0,np.sin(b),np.cos(b)]]); Z=np.array([[np.cos(g),-np.sin(g),0],[np.sin(g),np.cos(g),0],[0,0,1]]); R=Z@X@R
    k=H/span; Q=(P-np.array(c))@R.T; M=N@R.T; sx=W/2+Q[:,0]*k; sy=H/2-Q[:,1]*k; sz=Q[:,2]; nor=np.zeros((H,W,3)); zb=np.full((H,W),-1e9); uvs=np.zeros((H,W,2))
    for t in F:
        x,y,z=sx[t],sy[t],sz[t]; D=(y[1]-y[2])*(x[0]-x[2])+(x[2]-x[1])*(y[0]-y[2])
        if abs(D)<1e-9: continue
        x0,x1=int(max(x.min(),0)),int(min(x.max()+1,W-1)); y0,y1=int(max(y.min(),0)),int(min(y.max()+1,H-1))
        if x0>x1 or y0>y1: continue
        gx,gy=np.meshgrid(np.arange(x0,x1+1),np.arange(y0,y1+1)); u=((y[1]-y[2])*(gx-x[2])+(x[2]-x[1])*(gy-y[2]))/D; v=((y[2]-y[0])*(gx-x[2])+(x[0]-x[2])*(gy-y[2]))/D; w=1-u-v; d=u*z[0]+v*z[1]+w*z[2]
        ok=(u>=-1e-4)&(v>=-1e-4)&(w>=-1e-4)&(d>zb[gy,gx])
        if ok.any(): B=np.stack([u[ok],v[ok],w[ok]],1); uvs[gy[ok],gx[ok]]=B@U[t]; n=B@M[t]; n/=np.maximum(np.linalg.norm(n,axis=1,keepdims=True),1e-9); n[n[:,2]<0]*=-1; nor[gy[ok],gx[ok]]=n; zb[gy[ok],gx[ok]]=d[ok]
    q=(uvs%1)*512-.5; i=np.floor(q).astype(int); f=q-i; g=lambda a,b:tex[(i[...,1]+b)%512,(i[...,0]+a)%512]; fx,fy=f[...,:1],f[...,1:]; return (g(0,0)*(1-fx)+g(1,0)*fx)*(1-fy)+(g(0,1)*(1-fx)+g(1,1)*fx)*fy,nor,zb,uvs%1
VIEW={'judy':((.3,0,67.3),16.6,24,3,-5),'xavier':((-.1,0,69.0),18.6,26,3,-4)}[who]
H=1400; W=H*43//94; K=H/94; alb,nor,dep,uv=passes(*scene(),W,H,*VIEW); bg=dep<-1e8; lum=alb@[.3,.59,.11]; r,g,b=np.moveaxis(alb,-1,0)
light=np.array([-.5,.55,.67]); light/=np.linalg.norm(light); lit=np.clip(nor@light,0,1); U,V=uv[...,0],uv[...,1]
step=np.where(bg,-40,dep); edge=(np.abs(step-np.roll(step,3,1))>.55)|(np.abs(step-np.roll(step,3,0))>.55); edge[:4]=edge[-4:]=False; edge[:,:4]=edge[:,-4:]=False; edge=grow(edge,iterations=int(K*.20))
if who=='judy':
    hair=(U>.295)&(U<.465)&(V<.25)&~bg; fine=G(lum,K*.10)-G(lum,K*1.1); strand=hair&(fine>.018)&(lit>.38)
    skin=~bg&~hair; ink=hair&~strand; tone=lum*(.55+.6*lit); ink|=skin&(G(tone,K*.16)<.30)
else:
    hair=~bg&(V>.62)&(U>.19)&(U<.47)&(lum<.35)&(alb.max(-1)-alb.min(-1)<.2); fine=G(lum,K*.10)-G(lum,K*.9); strand=hair&(fine>.030)&(lit>.62)
    skin=~bg&~hair; band=~bg&(r>b*2.4)&(r>.30)&(alb.max(-1)-alb.min(-1)>.25); band=G(band.astype(float),K*.4)>.5; ink=hair&~strand; near=G(np.where(skin,lum,0),K*5)/np.maximum(G(skin.astype(float),K*5),1e-3); tone=lum/np.maximum(near,.05)*(.45+.75*lit); ink|=skin&~band&(G(tone,K*.16)<.60); ink|=band&(G(band.astype(float),K*.45)<.80); ink&=~band|(G(band.astype(float),K*.45)<.80)
ink|=edge; ink=G(ink.astype(float),K*.15)>.5
lab,n=label(ink); size=np.bincount(lab.ravel()); ink&=size[lab]>K*K*.5; lab,n=label(~ink); size=np.bincount(lab.ravel()); ink|=size[lab]<K*K*.45 # specks
im=Image.fromarray((ink*255).astype('u1')); art=im.filter(ImageFilter.GaussianBlur(K*.22))
x=milo.parse(gh2.read('ui/gen/sel_character.milo_ps2')); q=next(b for (c,n),b in zip(x.entries,x.bodies) if n=='char_locked.tex')[-(32+64+64*128//2):]
head,inks,px=q[:32],np.frombuffer(q[32:96],'u1').reshape(16,4),np.frombuffer(q[96:],'u1'); a=inks[np.stack([px&15,px>>4],1).reshape(128,64)][...,3].astype(float)
a[16:110,10:53]=np.asarray(art.resize((43,94),Image.LANCZOS)).astype(float)*109/255
i=np.abs(a[...,None]-inks[:,3].astype(float)).argmin(-1).reshape(-1,2); o=head+inks.tobytes()+(i[:,0]|i[:,1]<<4).astype('u1').tobytes(); assert head[:2]==b'\1\4' and len(o)==4192; open(AT+'portrait.bmp','wb').write(o)
if len(sys.argv)>2:
    s=Image.new('L',(W+700+W,H),255); s.paste(Image.eval(im,lambda v:255-v),(0,0)); s.paste(Image.fromarray((255-np.minimum(a*2,255)).astype('u1')).resize((700,1400),Image.LANCZOS),(W,0)); s.paste(Image.fromarray((np.where(bg,1,lum)*255).astype('u1')),(W+700,0)); s.resize((s.width//2,s.height//2)).save(sys.argv[2])
