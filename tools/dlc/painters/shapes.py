"""What the guitars built from nothing share: a banded body, a neck, tuners, and the sheet their paint is laid out on. Places are in the Dean's plan:
x across (428 the middle, the thickest string's side less), y down from the nut at 268."""
import os,sys; os.environ.setdefault('DLC_WORK',os.getcwd()); sys.path[:0]=[os.path.dirname(os.path.abspath(__file__)),os.path.dirname(os.path.dirname(os.path.abspath(__file__)))]
import numpy as np; from types import SimpleNamespace as NS; from PIL import Image,ImageDraw,ImageFont,ImageFilter
from dean import Mesh,ears,inset,box,drum,tube,layer,rough,X,Z,S,OX,OY,CW,CH,K,T
from ps10 import abalone,mid
# boxes for the parts, on a picture of 512; the front, the back and the headstock's two sides fill what is left above
BOARD=(0,426,512,470); BACK=(2,474,510,492); PU=(282,230,402,290); BR=(282,294,402,324); TP=(282,328,402,348); KN=(282,352,322,392); KS=(282,396,322,404); MET=(326,352,356,392); DARK=(360,352,390,392); PEARL=(394,352,424,382); SW=(430,292,460,322); CREAM=(464,292,480,308); BLACK=(484,292,500,308); SIDE=(430,326,460,346); EXTRA=(464,326,508,370)
FRONT,REAR,FACE1,FACE2=(0,0,279,425),(279,0,430,228),(430,0,512,168),(430,168,512,290)
c=lambda *v:np.array(v,'f4')/255
def fit(P,box,q=9): # where a plan lies in a box of the picture: (left, top, picture dots per plan dot)
    x,y=[p[0] for p in P],[p[1] for p in P]; q=min(q,(box[2]-box[0]-7)/(max(x)-min(x)),(box[3]-box[1]-7)/(max(y)-min(y))); return box[0]+4-min(x)*q,box[1]+4-min(y)*q,q
def slab(M,P,top,bot,fr,bk,bev,bands): # its face and its back from their pictures; down its side bands of one colour: [(from this deep, its box)]
    I,o=inset(P,bev/S); t=ears(P); at=lambda g,q:(g[0]+q[0]*g[2],g[1]+q[1]*g[2]); N=len(P); nn=lambda k,y:np.array([-o[k][0],y,-o[k][1]])/np.sqrt(1+y*y); pt=lambda q,y:(X(q[0]),y,Z(q[1]))
    a=[M.v(pt(I[k],top(I[k][1])),(0,1,0),at(fr,I[k])) for k in range(N)]; d=[M.v(pt(I[k],bot(I[k][1])),(0,-1,0),at(bk,I[k])) for k in range(N)]
    for q in t: M.tri(*(a[i] for i in q)); M.tri(*(d[i] for i in q))
    for b,(deep,u) in enumerate(bands):
        u=mid(u); last=b==len(bands)-1; edge=lambda y,n:[M.v(pt(P[k],y(P[k][1])),nn(k,n),u) for k in range(N)]
        r=[[M.v(pt(I[k],top(I[k][1])),nn(k,1.2),u) for k in range(N)],edge(lambda y:top(y)-bev,.45)] if b==0 else [edge(lambda y:top(y)-deep,.1)]
        r+=[edge(lambda y:bot(y)+bev,-.35),[M.v(pt(I[k],bot(I[k][1])),nn(k,-1.5),u) for k in range(N)]] if last else [edge(lambda y:top(y)-bands[b+1][0],0)]
        for p,q in zip(r,r[1:]):
            for k in range(N): j=(k+1)%N; M.quad(p[k],p[j],q[j],q[k])
def neck(M,w0,w1,nut,end,edge=CREAM,top=.56): # half widths at the nut and at its end
    st=[(nut+(end-nut)*f,w0+(w1-w0)*f) for f in(0,.33,.67,1)]; prof=[(1,top),(1,.30),(1,.24),(.86,-.18),(.42,-.52),(-.42,-.52),(-.86,-.18),(-1,.24),(-1,.30),(-1,top)]; u=lambda y:(y-nut)/(end-nut); rings=[];tops=[]
    for y,w in st:
        deep=1+.12*u(y); tops.append([M.v((X(428-s*w),top,Z(y)),(0,1,0),(BOARD[0]+1+(BOARD[2]-BOARD[0]-2)*u(y),(BOARD[1]+BOARD[3])/2-s*(BOARD[3]-BOARD[1]-2)/2)) for s in(1,-1)]); r=[]
        for k,(a,b) in enumerate(prof):
            n=np.array([a*(1 if k not in(4,5) else .5),0. if k in(0,1,2,7,8,9) else (-.5 if k in(3,6) else -1),0.]); n/=np.linalg.norm(n)
            r.append(M.v((X(428-a*w),b*(deep if b<0 else 1),Z(y)),tuple(n),mid(edge) if k in(0,1,8,9) else (BACK[0]+2+(BACK[2]-BACK[0]-4)*u(y),BACK[1]+1+(BACK[3]-BACK[1]-2)*(k-2)/5)))
        rings.append(r)
    for (a,b),(r,q) in zip(zip(tops,tops[1:]),zip(rings,rings[1:])): M.quad(a[0],a[1],b[1],b[0]); [M.quad(r[k],r[k+1],q[k+1],q[k]) for k in(0,2,3,4,5,6,8)]
    M.quad(*[M.v((X(428-s*w1),y,Z(end)),(0,0,-1),mid(edge)) for s,y in((1,top),(-1,top),(-1,0),(1,0))])
def tuner(M,p,b,h,uv=PEARL,size=1.): # a post at p and a button at b, h the headstock's face there
    (x,y),(bx,by)=p,b; s=-1 if x<428 else 1; drum(M,x,y,.24,h-.02,h+.10,8,MET,MET,1); drum(M,x,y,.13,h+.10,h+.44,5,MET,MET,.9); yb=h-.26; tube(M,[(X(x+s*6),yb,Z(y)),(X(bx-s*7*size),yb,Z(by))],.08,MET,3)
    a=[(-8*size,-6.2*size,.10),(-8*size,6.2*size,.10),(8*size,8.8*size,.13),(8*size,-8.8*size,.13)]; at=lambda dx,dz:(uv[0]+15+dx*1.3*s/size,uv[1]+15+dz*1.3/size)
    for up in(1,-1): M.quad(*[M.v((X(bx+s*dx),yb+up*(t+.05),Z(by+dz)),(0,up,0),at(dx,dz)) for dx,dz,t in a])
    for i in range(4):
        g,q=a[i],a[(i+1)%4]; n=[(s,0,0),(0,0,-1),(-s,0,0),(0,0,1)][i]; M.quad(*[M.v((X(bx+s*e[0]),yb+v*(e[2]+.05),Z(by+e[1])),n,at(e[0]*.8,e[1]*.8)) for e,v in((g,1),(q,1),(q,-1),(g,-1))])
def plate(M,P,lo,hi,g,side=MET): # a thin sheet lying on a face
    t=ears(P); N=len(P); h=hi if callable(hi) else lambda y:hi; l=lo if callable(lo) else lambda y:lo; _,o=inset(P,.1); a=[M.v((X(x),h(y),Z(y)),(0,1,0),(g[0]+x*g[2],g[1]+y*g[2])) for x,y in P]
    for q in t: M.tri(*(a[i] for i in q))
    u=mid(side); r=[[M.v((X(x),f(y),Z(y)),(-o[k][0],.4,-o[k][1]),u) for k,(x,y) in enumerate(P)] for f in(h,l)]
    for k in range(N): j=(k+1)%N; M.quad(r[0][k],r[0][j],r[1][j],r[1][k])
def pill(cx,cy,w,h,n=5): # an upright box with round ends, wider than tall: its outline
    r=h/2; A=np.linspace(-np.pi/2,np.pi/2,n); return [(cx-(w/2-r)-r*np.cos(t),cy+r*np.sin(t)) for t in A]+[(cx+(w/2-r)+r*np.cos(t),cy-r*np.sin(t)) for t in A]
def done(M,C): # every triangle turned to where its points look
    p,n,uv,f=(np.array(a,'f4') for a in(M.p,M.n,M.u,M.f)); f=f.astype('i4'); n/=np.linalg.norm(n,axis=1,keepdims=True)
    w=(np.cross(p[f[:,1]]-p[f[:,0]],p[f[:,2]]-p[f[:,0]])*n[f].mean(1)).sum(1)<0; f[w]=f[w][:,::-1]; q=NS(v=np.zeros(len(p),[('p','f4',3),('n','f4',3),('uv','f4',2)]),f=f); q.v['p'],q.v['n'],q.v['uv']=p,n,uv; q.count=C; return q
# --- paint
mix=lambda a,b,m:a*(1-m[...,None])+b*m[...,None]
poly=lambda P,b=.3:layer(lambda d,p:d.polygon(p(P),fill=255),b); rng=lambda P,d:[tuple(v) for v in inset(P,d)[0]]
dots=lambda L,r,b=.25:layer(lambda d,p:[d.ellipse(p([(x-r,y-r),(x+r,y+r)]),fill=255) for x,y in L],b)
def grid(): yy,xx=np.mgrid[0:CH*K,0:CW*K].astype('f4'); return xx/K+OX,yy/K+OY
def crystals(f,inside,x0,y0,x1,y1,seed=5): # rows of cut crystals: each a bright ring, a dark table and a glint, on silver
    dx,dy=9.5,8.1; r=np.random.default_rng(seed); at=[(x0+dx*(i+.5*(j%2))+r.uniform(-.5,.5),y0+dy*j+r.uniform(-.4,.4)) for j in range(int((y1-y0)/dy)+1) for i in range(int((x1-x0)/dx)+1)]
    def draw(d,p):
        e=lambda x,y,a,col:d.ellipse(p([(x-a,y-a),(x+a,y+a)]),fill=col)
        for x,y in at:
            v=int(r.integers(-22,22)); k=int(r.integers(0,12)); e(x+.4,y+.7,4.7,(122,123,128)); e(x,y,4.4,(238+v//3,239+v//3,241+v//3)); e(x+.2,y+.4,3.0,(178+v,179+v,184+v)); e(x,y,1.9,(98+v,99+v,106+v)); a=r.uniform(-2.6,-.6); e(x+2.5*np.cos(a),y+2.5*np.sin(a),1.15,(255,255,255))
            if k<2: e(x-1.2,y+1.4,1.0,((150,190,235),(235,190,160))[k])
    return mix(mix(f,c(200,201,204),inside),layer(draw,.12,'RGB'),inside)
def words(text,font,size,box,turn=90): # lettering squeezed into a box of the plan, as a mask
    ft=ImageFont.truetype(font,size); im=Image.new('L',(int(ft.getlength(text))+size,size*2)); ImageDraw.Draw(im).text((im.width/2,size),text,font=ft,fill=255,anchor='mm',stroke_width=max(1,size//45)); im=im.crop(im.getbbox()).rotate(turn,expand=True)
    x0,y0,x1,y1=[int(round(v)) for v in((box[0]-OX)*K,(box[1]-OY)*K,(box[2]-OX)*K,(box[3]-OY)*K)]; m=np.zeros((CH*K,CW*K),'f4'); m[y0:y1,x0:x1]=np.asarray(im.resize((x1-x0,y1-y0),Image.LANCZOS))/255.; return m
class Sheet:
    Q=2
    def __init__(s,col=(10,10,12)): s.t=np.zeros((T*s.Q,T*s.Q,3),'f4')+c(*col)
    def put(s,img,g,r): # a painting of the plan, laid in a box
        Q=s.Q; vv,uu=(np.mgrid[0:T*Q,0:T*Q]+.5)/Q; im=Image.fromarray((np.clip(img,0,1)*255).astype('u1')); z=g[2]*Q; im=im.resize((int(CW*z),int(CH*z)),Image.LANCZOS); a=np.asarray(im).astype('f4')/255; u=((uu-g[0])/g[2]-OX)*z; v=((vv-g[1])/g[2]-OY)*z
        on=(uu>=r[0])&(uu<r[2])&(vv>=r[1])&(vv<r[3]); s.t[on]=a[np.clip(v,0,im.height-1).astype(int),np.clip(u,0,im.width-1).astype(int)][on]
    def part(s,B,f): # f draws it eight times as large
        Q,q=s.Q,8; w,h=B[2]-B[0],B[3]-B[1]; im=Image.new('RGB',(w*q,h*q)); f(ImageDraw.Draw(im),w*q,h*q,im); s.t[B[1]*Q:B[3]*Q,B[0]*Q:B[2]*Q]=np.asarray(im.resize((w*Q,h*Q),Image.LANCZOS)).astype('f4')/255
    def flat(s,B,col): s.part(B,lambda d,w,h,im:d.rectangle((0,0,w,h),fill=col))
    def metal(s,B,col=(208,209,214)): s.part(B,lambda d,w,h,im:[d.line((0,y,w,y),fill=tuple(int(min(255,v*(.72+.34*np.sin(y/h*np.pi)))) for v in col)) for y in range(h)])
    def pearl(s,B=PEARL,col=(246,247,250)): s.part(B,lambda d,w,h,im:im.paste(Image.fromarray((np.clip(.86+.05*np.sin(np.mgrid[0:h,0:w][0]/26+np.mgrid[0:h,0:w][1]/60),0,1)[...,None]*np.array(col)).astype('u1'))))
    def round(s,col,shine=34): s.part(BACK,lambda d,w,h,im:[d.line((0,y,w,y),fill=tuple(int(min(255,v+shine*np.exp(-((y/h-.4)/.07)**2))) for v in col)) for y in range(h)]) # the neck's back
    def out(s,size=512): return np.asarray(Image.fromarray((np.clip(s.t,0,1)*255).astype('u1')).resize((size,size),Image.LANCZOS)).astype('f4')/255
BARS=False # the tremolo arms: off, and no hand can run through one
def board(scale,span,frets,inlay,wood=(30,25,24),edge=(238,234,220),wire=(200,200,196),seed=9): # inlay(d,fret places,w,h,im); edge None: no binding
    def f(d,w,h,im):
        r=np.random.default_rng(seed); d.rectangle((0,0,w,h),fill=wood)
        for _ in range(900): x,y=r.integers(0,w),r.integers(0,h); k=int(r.integers(-9,10)); d.line((x,y,x+r.integers(60,260),y),fill=tuple(v+k for v in wood),width=int(r.integers(1,5)))
        fr=[scale/span*w*(1-2**(-n/12)) for n in range(frets+1)]
        for n in range(1,frets+1): d.line((fr[n]+3,0,fr[n]+3,h),fill=(12,10,10),width=8); d.line((fr[n],0,fr[n],h),fill=wire,width=9)
        inlay(d,fr,w,h,im)
        if edge: e=h*.045; d.rectangle((0,0,w,e),fill=edge); d.rectangle((0,h-e,w,h),fill=edge); d.rectangle((w-14,0,w,h),fill=edge)
    return f
