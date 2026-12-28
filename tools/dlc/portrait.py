"""Midori's card for the menus' column of portraits, inked as GH2's own are: the head's shape and strands from the pack's
model, the face's lines by hand, on the paper of GH2's "not yet" card. Makes portrait.bmp beside the model: 64 by 128, 16 inks."""
import os,sys;HERE=os.path.dirname(os.path.abspath(__file__)).replace("\\","/")+"/";WORK=os.environ["DLC_WORK"].replace("\\","/").rstrip("/")+"/" # the folder with what was taken off the discs, and where what is made goes
import struct;sys.path.insert(0,HERE)
import numpy as np,gh2,milo,m28
from PIL import Image,ImageDraw,ImageFilter
AT=WORK+'pack/characters/midori1/'
def scene():
    x=milo.parse(open(AT+'menu.milo','rb').read()); P=[];N=[];U=[];F=[];o=0
    for (c,n),b in zip(x.entries,x.bodies):
        if c=='Tex' and n=='midori.tex': T=b
        if c!='Mesh' or not n.startswith('midori.'): continue
        m=m28.read(b); P.append(m.verts[:,:3]);N.append(m.verts[:,3:6]);U.append(m.verts[:,10:12]);F.append(m.faces+o);o+=len(m.verts)
    i=len(T)-1024-512*512; pal=np.frombuffer(T[i:i+1024],'u1').reshape(256,4); idx=np.arange(256); idx=(idx&~0x18)|((idx&8)<<1)|((idx&16)>>1)
    return (*map(np.concatenate,(P,N,U,F)),(pal[idx][np.frombuffer(T[i+1024:],'u1').reshape(512,512)][:,:,:3]/255.).astype('f4'))
def passes(P,N,U,F,tex,W,H,c,span,yaw,pitch,roll):
    a,b,g=np.radians([yaw,pitch,roll]); R=np.array([[-np.cos(a),np.sin(a),0],[0,0,1],[np.sin(a),np.cos(a),0]]); X=np.array([[1,0,0],[0,np.cos(b),-np.sin(b)],[0,np.sin(b),np.cos(b)]]); Z=np.array([[np.cos(g),-np.sin(g),0],[np.sin(g),np.cos(g),0],[0,0,1]]); R=Z@X@R
    k=H/span; Q=(P-np.array(c))@R.T; M=N@R.T; sx=W/2+Q[:,0]*k; sy=H/2-Q[:,1]*k; sz=Q[:,2]; alb=np.ones((H,W,3),'f4')*2; nor=np.zeros((H,W,3),'f4'); zb=np.full((H,W),-1e9); T=512
    for t in F:
        x,y,z=sx[t],sy[t],sz[t]; D=(y[1]-y[2])*(x[0]-x[2])+(x[2]-x[1])*(y[0]-y[2])
        if abs(D)<1e-9: continue
        x0,x1=int(max(x.min(),0)),int(min(x.max()+1,W-1)); y0,y1=int(max(y.min(),0)),int(min(y.max()+1,H-1))
        if x0>x1 or y0>y1: continue
        gx,gy=np.meshgrid(np.arange(x0,x1+1),np.arange(y0,y1+1)); u=((y[1]-y[2])*(gx-x[2])+(x[2]-x[1])*(gy-y[2]))/D; v=((y[2]-y[0])*(gx-x[2])+(x[0]-x[2])*(gy-y[2]))/D; w=1-u-v; d=u*z[0]+v*z[1]+w*z[2]
        ok=(u>=-1e-4)&(v>=-1e-4)&(w>=-1e-4)&(d>zb[gy,gx])
        if not ok.any(): continue
        B=np.stack([u[ok],v[ok],w[ok]],1); uv=(B@U[t])%1*T-.5; i=np.floor(uv).astype(int); f=uv-i; i0,j0=i[:,0]%T,i[:,1]%T; i1,j1=(i0+1)%T,(j0+1)%T; fx,fy=f[:,:1],f[:,1:]
        alb[gy[ok],gx[ok]]=(tex[j0,i0]*(1-fx)+tex[j0,i1]*fx)*(1-fy)+(tex[j1,i0]*(1-fx)+tex[j1,i1]*fx)*fy; n=B@M[t]; n/=np.maximum(np.linalg.norm(n,axis=1,keepdims=True),1e-9); n[n[:,2]<0]*=-1; nor[gy[ok],gx[ok]]=n; zb[gy[ok],gx[ok]]=d[ok]
    return alb,nor,zb
W,H=1035,1500; alb,nor,dep=passes(*scene(),W,H,(.9,-.05,64.6),17.2,-33,6,8); K=W/517.5
def B(a,r): # soft, three boxes
    a=a.astype('f8'); n=max(1,int(round(r*.95)))
    for _ in range(3):
        for ax in (0,1):
            p=np.pad(a,[(n+1,n) if i==ax else (0,0) for i in (0,1)],mode='edge'); c=np.cumsum(p,ax); a=(np.take(c,range(2*n+1,c.shape[ax]),ax)-np.take(c,range(0,c.shape[ax]-2*n-1),ax))/(2*n+1)
    return a
bg=dep<-1e8; r,g,b=[np.where(bg,1,alb[...,i]) for i in range(3)]; lum=.3*r+.59*g+.11*b
sat=np.maximum.reduce([r,g,b])-np.minimum.reduce([r,g,b])
hair=~bg&((b>r*1.12)&(b>g*1.5)|(lum<.10)); hair=B(hair,3)>.5
ball=~bg&(r>b*2.6)&(r>.5); yy,xx=np.mgrid[:H,:W]/K; ball&=yy<255; ball=B(ball,4)>.5
face=~bg&~hair&~ball
# --- the hair: black, with strands left white where it catches light
fine=lum-B(lum,14); light=np.array([-.45,.62,.64]); light/=np.linalg.norm(light); shine=np.clip(nor@light,0,1)
band=np.clip((shine-.80)/.2,0,1); white=hair&(B(fine,3.2)>(.040-.046*band))&(shine>.45)
ink=hair&~white
ink=B(ink,2.2)>.5
im=Image.fromarray((ink*255).astype('u1')); d=ImageDraw.Draw(im); S=lambda q:[(x*K,y*K) for x,y in q]
def curve(q,n=24): # through the points
    q=np.array(q,float); p=np.vstack([2*q[0]-q[1],q,2*q[-1]-q[-2]]); out=[]
    for i in range(1,len(p)-2):
        for t in np.linspace(0,1,n,endpoint=False):
            out.append(.5*((2*p[i])+(p[i+1]-p[i-1])*t+(2*p[i-1]-5*p[i]+4*p[i+1]-p[i+2])*t*t+(3*p[i]-p[i-1]-3*p[i+1]+p[i+2])*t**3))
    return np.array(out+[q[-1]])
BOLD=1.0
def stroke(q,w0,w1=None,mid=None,c=255): # a brush: its width at the ends and in the middle
    c_=curve(q); n=len(c_); w1=w0 if w1 is None else w1; mid=max(w0,w1) if mid is None else mid
    for i,(x,y) in enumerate(c_):
        t=i/(n-1); w=BOLD*((1-t)*w0+t*w1)*(1-4*t*(1-t))+mid*4*t*(1-t); w=max(w,.6)
        d.ellipse([(x-w/2)*K,(y-w/2)*K,(x+w/2)*K,(y+w/2)*K],fill=c)
def fill(q,c=255): d.polygon(S(curve(q+[q[0]])),fill=c)
def flat(q,c=255): d.polygon(S(q),fill=c)
# outlines of everything against the paper, of hair against skin, and of the balls
def edge(m,wd): a=B(m,1.2)>.5; e=(B(a,wd*K/2)>.12)&(B(a,wd*K/2)<.88); return e
lines=edge(~bg,5)|edge(ball,5.5)
arr=np.asarray(im)>0; arr=arr|lines; im=Image.fromarray((arr*255).astype('u1')); d=ImageDraw.Draw(im)
# the hair ties: round, lit from the upper left
for (cx,cy,r_) in ((217,190,62),(421,177,64)):
    d.ellipse([(cx-r_-4)*K,(cy-r_-4)*K,(cx+r_+4)*K,(cy+r_+4)*K],fill=255); d.ellipse([(cx-r_+2)*K,(cy-r_+2)*K,(cx+r_-2)*K,(cy+r_-2)*K],fill=0)
    d.ellipse([(cx-r_+14)*K,(cy-r_+10)*K,(cx+r_+8)*K,(cy+r_+4)*K],fill=0)
    m=Image.new('L',im.size,0); q=ImageDraw.Draw(m); q.ellipse([(cx-r_+2)*K,(cy-r_+2)*K,(cx+r_-2)*K,(cy+r_-2)*K],fill=255); q.ellipse([(cx-r_-20)*K,(cy-r_-24)*K,(cx+r_-22)*K,(cy+r_-24)*K],fill=128)
    a_=np.asarray(m); o=np.asarray(im).copy(); yy_,xx_=np.mgrid[:H,:W]/K; o[(xx_-cx)**2+(yy_-cy)**2>(r_+4)**2]=np.asarray(im)[(xx_-cx)**2+(yy_-cy)**2>(r_+4)**2]
    inside=(xx_-cx)**2+(yy_-cy)**2<(r_-3)**2; ring=(xx_-cx)**2+(yy_-cy)**2<(r_+4)**2; lit=(xx_-cx+16)**2+(yy_-cy+18)**2<(r_-6)**2
    o[ring]=255; o[inside&lit]=0; im=Image.fromarray(o); d=ImageDraw.Draw(im)
    stroke([(cx-34,cy-8),(cx-30,cy-26),(cx-14,cy-38)],2,2,5)
# strands of light
for q,w in [([(152,134),(112,150),(92,200),(88,262)],5),([(140,146),(118,176),(106,226)],4),([(60,150),(74,220),(66,330),(70,420)],5),([(36,140),(48,230),(40,340),(48,470)],5),([(80,112),(110,112),(140,124)],4),
    ([(400,262),(438,300),(462,362),(466,408)],5),([(372,262),(420,310),(440,380)],4),([(430,262),(474,310),(490,372)],4),([(404,370),(414,440),(410,520),(400,600)],5),([(424,390),(430,450),(424,530)],3),
    ([(330,214),(352,250),(362,300),(362,340)],5),([(300,206),(330,250),(338,320)],4),([(500,84),(470,96),(456,120)],5),([(517,110),(492,120),(480,134)],4),([(180,520),(194,570),(206,618)],3)]: stroke(q,1,1,w,c=0)
BOLD=1.55 # the face's lines
# the shadow under the jaw and behind the ear
fill([(262,655),(300,652),(345,640),(385,612),(400,590),(412,560),(440,540),(446,575),(444,622),(420,640),(400,668),(330,684),(286,664)])
# the face's own outline
stroke([(161,470),(166,505),(182,545),(205,590),(226,628),(250,650),(272,656)],3,4,6)
stroke([(272,656),(310,650),(350,632),(388,600)],4,7,6)
# eyes: lids like wings, the iris, a light in it
flat([(266,480),(282,462),(304,449),(330,443),(370,432),(358,456),(338,474),(320,468),(300,468),(284,478)])
flat([(136,458),(160,456),(184,457),(204,468),(212,492),(196,480),(178,472),(158,472)])
d.ellipse([286*K,454*K,325*K,488*K],fill=255); d.ellipse([297*K,461*K,305*K,469*K],fill=0)
d.ellipse([168*K,462*K,199*K,493*K],fill=255); d.ellipse([176*K,469*K,183*K,476*K],fill=0)
stroke([(280,482),(300,487),(322,482),(338,470)],2,3,4)
stroke([(172,488),(186,492),(202,488)],2,2,3)
# nose and lips
stroke([(226,488),(222,512),(216,532)],1,3,3)
fill([(214,540),(222,546),(236,548),(248,552),(262,545),(258,538),(246,544),(232,543),(222,536)])
fill([(216,584),(224,573),(236,571),(244,574),(256,570),(274,574),(296,576),(280,586),(262,588),(240,588),(226,590)])
stroke([(224,594),(238,607),(256,608),(276,596)],4,4,8)
# the ear
stroke([(440,442),(456,424),(478,418),(496,428),(494,456),(480,486),(462,508),(446,512)],4,4,6)
stroke([(456,446),(470,438),(480,446),(470,470),(458,484)],2,3,5)
# collar
stroke([(284,654),(286,692),(330,706),(384,702),(440,690),(474,668)],4,5,6)
stroke([(284,692),(240,706),(194,712)],5,3,6); stroke([(194,712),(180,750)],4,4,5)
stroke([(446,626),(474,668),(517,676)],5,5,6); stroke([(300,706),(330,750)],4,4,5); stroke([(384,702),(350,750)],4,4,5)
d.ellipse([308*K,687*K,328*K,712*K],fill=255)
box=[int(v*K) for v in (76,84,494,690)]; art=im.crop(box).filter(ImageFilter.GaussianBlur(2))
x=milo.parse(gh2.read('ui/gen/sel_character.milo_ps2')); b=next(b for (c,n),b in zip(x.entries,x.bodies) if n=='char_locked.tex'); b=b[-(32+64+64*128//2):]
head,inks,px=b[:32],np.frombuffer(b[32:96],'u1').reshape(16,4),np.frombuffer(b[96:],'u1'); a=np.stack([px&15,px>>4],1).reshape(128,64); a=inks[a][...,3].astype(float)
a[16:110,10:53]=np.asarray(art.convert('L').resize((43,94),Image.LANCZOS)).astype(float)*109/255
i=np.abs(a[...,None]-inks[:,3].astype(float)).argmin(-1).reshape(-1,2); out=head+inks.tobytes()+(i[:,0]|i[:,1]<<4).astype('u1').tobytes()
assert head[:2]==b'\1\4' and len(out)==4192; open(AT+'portrait.bmp','wb').write(out); print(AT+'portrait.bmp')
if len(sys.argv)>1: Image.fromarray((255-np.minimum(a*2.3,255)).astype('u1')).resize((384,512)).save(sys.argv[1])
