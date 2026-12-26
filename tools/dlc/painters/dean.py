"""Dimebag Darrell's 1981 Dean ML, built from nothing: traced from a front photo (its pixels are the plan), painted by hand. python dean.py counts it"""
import os,sys; os.environ.setdefault('DLC_WORK',os.getcwd()); sys.path[:0]=['tools']
import numpy as np; from types import SimpleNamespace as NS; from PIL import Image,ImageDraw,ImageFont,ImageFilter
S=.0422; X=lambda x:(428-x)*S; Z=lambda y:14.85+(268-y)*S; T=512
BODY=[(401,712),(384,727),(347,742),(337,752),(341,785),(355,858),(353,876),(338,916),(296,1018),(250,1124),(219,1208),(219,1228),(228,1239),(242,1240),(255,1231),(300,1178),(345,1121),(390,1062),(408,1048),(428,1043),(447,1048),(465,1063),(506,1121),(558,1181),(603,1227),(618,1234),(633,1230),(639,1215),(635,1198),(598,1088),(558,972),(533,890),(531,872),(545,834),(580,750),(612,664),(613,649),(605,639),(593,638),(582,647),(540,697),(516,717),(494,726),(472,720),(458,704)]
HEAD=[(406,262),(405,250),(385,205),(355,62),(357,46),(366,43),(376,50),(428,121),(479,50),(488,43),(495,48),(495,62),(471,205),(452,250),(451,262)]
TILT=.21 # the headstock leans back
# where things lie on the picture: (left, top, picture dots per photo dot), and boxes for the parts
FR=(4-217*.557,4-636*.557,.557); BK=(478+0*.557-217*.557-234,4-636*.557,.557); HF=(4-353*.715,350-41*.715,.715); HB=(110-353*.715,350-41*.715,.715)
BOARD=(216,350,508,386); BACK=(216,390,508,420); PN=(216,424,304,464); PB=(216,468,304,508); TR=(308,424,398,508); KN=(402,424,442,464); KS=(402,466,442,474); MET=(446,424,476,464); DARK=(480,424,508,464); STRAP=(446,468,476,498); JACK=(402,478,432,508); CLAMP=(480,468,508,486); WOOD=(480,490,508,508)
class Mesh:
    def __init__(s): s.p,s.n,s.u,s.f=[],[],[],[]
    def v(s,p,n,u): s.p.append(p); s.n.append(n); s.u.append((u[0]/T,u[1]/T)); return len(s.p)-1
    def tri(s,*t): s.f.append(t)
    def quad(s,a,b,c,d): s.f+= [(a,b,c),(a,c,d)]
def ears(P):
    P=[tuple(p) for p in P]; I=list(range(len(P))); cr=lambda a,b,c:(b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0]); s=np.sign(sum(P[i-1][0]*P[i][1]-P[i][0]*P[i-1][1] for i in range(len(P)))); out=[]
    while len(I)>3:
        best=None
        for k in range(len(I)):
            a,b,c=I[k-1],I[k],I[(k+1)%len(I)]
            if cr(P[a],P[b],P[c])*s<=1e-9: continue
            if any(cr(P[a],P[b],P[q])*s>=0 and cr(P[b],P[c],P[q])*s>=0 and cr(P[c],P[a],P[q])*s>=0 for q in I if q not in(a,b,c)): continue
            L=np.hypot(P[a][0]-P[c][0],P[a][1]-P[c][1]); best=min(best,(L,k,(a,b,c))) if best else (L,k,(a,b,c))
        out.append(best[2]); I.pop(best[1])
    return out+[tuple(I)]
def inset(P,d): # P goes round; moved inward by d
    P=np.array(P,float); a=P-np.roll(P,1,0); b=np.roll(P,-1,0)-P; a/=np.linalg.norm(a,axis=1,keepdims=True); b/=np.linalg.norm(b,axis=1,keepdims=True); s=np.sign(np.sum(P[:,0]*np.roll(P[:,1],-1)-np.roll(P[:,0],-1)*P[:,1])); na=np.c_[-a[:,1],a[:,0]]*s; nb=np.c_[-b[:,1],b[:,0]]*s; m=na+nb; m/=np.linalg.norm(m,axis=1,keepdims=True); return P+m*d/np.maximum((m*na).sum(1,keepdims=True),.6),-m
def slab(M,P,top,bot,fr,bk,bev,backbev): # P in photo dots, y by function of photo y
    I,o=inset(P,bev/S); I2,_=inset(P,backbev/S) if backbev else (np.array(P,float),0); E,_=inset(P,.10/S); t=ears(P); at=lambda g,q:(g[0]+q[0]*g[2],g[1]+q[1]*g[2]); pt=lambda q,y:(X(q[0]),y,Z(q[1])); N=len(P); nn=lambda k,y:np.array([-o[k][0],y,-o[k][1]])/np.sqrt(1+y*y)
    a=[M.v(pt(I[k],top(I[k][1])),(0,1,0),at(fr,I[k])) for k in range(N)]; b=[M.v(pt(P[k],top(P[k][1])-bev),nn(k,.45),at(fr,E[k])) for k in range(N)]
    c=[M.v(pt(P[k],bot(P[k][1])+backbev),nn(k,-.35),at(fr,E[k])) for k in range(N)]; d=[M.v(pt(I2[k],bot(I2[k][1])),(0,-1,0),at(bk,I2[k])) for k in range(N)]
    for q in t: M.tri(*(a[i] for i in q)); M.tri(*(d[i] for i in q))
    for k in range(N):
        j=(k+1)%N; M.quad(a[k],a[j],b[j],b[k]); M.quad(b[k],b[j],c[j],c[k])
        if backbev:
            if k==0: e=[M.v(pt(I2[i],bot(I2[i][1])),nn(i,-1.5),at(fr,E[i])) for i in range(N)]
            M.quad(c[k],c[j],e[j],e[k])
def box(M,x0,y0,x1,y1,lo,hi,uv,edge=.06,taper=0,side=None): # photo dots; its top shows uv
    e=taper/S; T4=[(x0+e,y0+e),(x1-e,y0+e),(x1-e,y1-e),(x0+e,y1-e)]; B4=[(x0,y0),(x1,y0),(x1,y1),(x0,y1)]; U=[(uv[0],uv[1]),(uv[2],uv[1]),(uv[2],uv[3]),(uv[0],uv[3])]; h=hi if callable(hi) else (lambda y:hi)
    a=[M.v((X(q[0]),h(q[1]),Z(q[1])),(0,1,0),u) for q,u in zip(T4,U)]; M.quad(*a); c=((uv[0]+uv[2])/2,(uv[1]+uv[3])/2)
    for k in range(4):
        j=(k+1)%4; n=[(0,.3,1),(-1,.3,0),(0,.3,-1),(1,.3,0)][k]; i=lambda u:(u[0]+(c[0]-u[0])*edge,u[1]+(c[1]-u[1])*edge)
        ua,ub=(U[k],U[j]) if side is None else ((side[0]+2,side[1]+2),(side[2]-2,side[1]+2)); la,lb=(i(U[k]),i(U[j])) if side is None else ((side[0]+2,side[3]-2),(side[2]-2,side[3]-2))
        M.quad(M.v((X(T4[k][0]),h(T4[k][1]),Z(T4[k][1])),n,ua),M.v((X(T4[j][0]),h(T4[j][1]),Z(T4[j][1])),n,ub),M.v((X(B4[j][0]),lo,Z(B4[j][1])),n,lb),M.v((X(B4[k][0]),lo,Z(B4[k][1])),n,la))
def drum(M,cx,cy,r,lo,hi,sides,uv,suv,top=1.0): # a knob, post or button standing on the face
    A=np.arange(sides)*2*np.pi/sides; c=((uv[0]+uv[2])/2,(uv[1]+uv[3])/2); R=(uv[2]-uv[0])/2-.5
    a=[M.v((X(cx)+r*top*np.cos(t),hi,Z(cy)+r*top*np.sin(t)),(.35*np.cos(t),.9,.35*np.sin(t)),(c[0]-R*np.cos(t),c[1]-R*np.sin(t))) for t in A]
    for k in range(1,sides-1): M.tri(a[0],a[k],a[k+1])
    rim=[(M.v((X(cx)+r*top*np.cos(t),hi,Z(cy)+r*top*np.sin(t)),(np.cos(t),.3,np.sin(t)),(suv[0]+(suv[2]-suv[0])*k/sides,suv[1])),M.v((X(cx)+r*np.cos(t),lo,Z(cy)+r*np.sin(t)),(np.cos(t),0,np.sin(t)),(suv[0]+(suv[2]-suv[0])*k/sides,suv[3]))) for k,t in enumerate(list(A)+[2*np.pi])]
    for (p,q),(r1,s1) in zip(rim,rim[1:]): M.quad(p,r1,s1,q)
def tube(M,pts,r,uv,sides=4):
    pts=np.array(pts,float); R=[]
    for k,p in enumerate(pts):
        d=pts[min(k+1,len(pts)-1)]-pts[max(k-1,0)]; d/=np.linalg.norm(d); u=np.cross(d,(0,1,0)); u/=np.linalg.norm(u); w=np.cross(u,d); f=k/(len(pts)-1); q=r[k] if np.ndim(r) else r
        R.append([M.v(tuple(p+q*(np.cos(a)*u+np.sin(a)*w)),tuple(np.cos(a)*u+np.sin(a)*w),(uv[0]+(uv[2]-uv[0])*i/sides,uv[1]+(uv[3]-uv[1])*f)) for i,a in enumerate(np.arange(sides)*2*np.pi/sides+np.pi/4)])
    for a,b in zip(R,R[1:]):
        for i in range(sides): j=(i+1)%sides; M.quad(a[i],a[j],b[j],b[i])
FACE=0.; HTOP=lambda y:.42+min(0,(y-258))*S*TILT
POSTS=[(386,127),(392,162),(399,197),(470,127),(464,162),(457,197)]
def model():
    M=Mesh(); C={}; mark=lambda n:C.__setitem__(n,len(M.f)-sum(C.values()))
    slab(M,BODY,lambda y:FACE,lambda y:FACE-1.62,FR,BK,.13,.13); mark('body')
    slab(M,HEAD,HTOP,lambda y:HTOP(y)-.52,HF,HB,.05,0); mark('headstock')
    # neck: flat board, straight board edges, round back
    st=[(262,22.3),(420,24.2),(590,26.6),(747,28.8)]; prof=[(1,.56),(1,.24),(.86,-.18),(.42,-.52),(-.42,-.52),(-.86,-.18),(-1,.24),(-1,.56)]; u=lambda y:(y-262)/485; rings=[];tops=[]
    for y,w in st:
        deep=1+.12*u(y); tops.append([M.v((X(428-s*w),.56,Z(y)),(0,1,0),(BOARD[0]+(BOARD[2]-BOARD[0])*u(y),(BOARD[1]+BOARD[3])/2-s*(BOARD[3]-BOARD[1]-2)/2*w/28.8)) for s in(1,-1)])
        r=[]
        for k,(a,b) in enumerate(prof): n=np.array([a*(1 if k not in(3,4) else .5),-.0 if k in(0,1,6,7) else (-.5 if k in(2,5) else -1),0.]); n/=np.linalg.norm(n); r.append(M.v((X(428-a*w),b*(deep if b<0 else 1),Z(y)),tuple(n),(BACK[0]+(BACK[2]-BACK[0])*u(y),BACK[1]+1+(BACK[3]-BACK[1]-2)*k/7)))
        rings.append(r)
    for (a,b),(r,q) in zip(zip(tops,tops[1:]),zip(rings,rings[1:])):
        M.quad(a[0],a[1],b[1],b[0]); [M.quad(r[k],r[k+1],q[k+1],q[k]) for k in range(7)]
    e=[M.v((X(428-s*28.8),y,Z(747)),(0,0,-1),(WOOD[0]+(3 if s>0 else 25),WOOD[1]+3+(14 if y<.3 else 0))) for s,y in((1,.56),(-1,.56),(-1,0),(1,0))]; M.quad(*e); mark('neck')
    box(M,404,252,452,268,.3,.78,CLAMP,taper=.04); mark('nut clamp')
    for x,y in POSTS:
        s=-1 if x<428 else 1; h=HTOP(y); drum(M,x,y,.2,h-.02,h+.42,5,MET,MET,.8)
        cx=x+s*30; yb=h-.36; a=lambda dx,dy,dz:(X(cx+s*dx),yb+dy,Z(y)+dz); m=lambda i,j:(MET[0]+2+i*13,MET[1]+3+j*17)
        q=[M.v(a(*d),tuple(np.array([-s*n[0],n[1],n[2]],float)/np.linalg.norm(n)),m(*w)) for d,n,w in(((-9,0,0),(-1,.2,0),(1,0)),((0,.13,0),(.1,1,0),(1,1)),((0,-.13,0),(.1,-1,0),(1,1)),((2,0,.42),(.2,.2,1),(0,1)),((2,0,-.42),(.2,.2,-1),(2,1)),((10,0,0),(1,.2,0),(1,2)))]
        for t in((0,3,1),(0,1,4),(0,2,3),(0,4,2),(5,1,3),(5,4,1),(5,3,2),(5,2,4)): M.tri(*(q[i] for i in t))
        tube(M,[(X(x+s*10),yb,Z(y)),(X(x+s*22),yb,Z(y))],.09,MET,3)
    mark('tuners')
    box(M,382,744,476,791,FACE-.02,.30,PN,taper=.03,side=DARK); box(M,383,845,475,890,FACE-.02,.30,PB,taper=.03,side=DARK); mark('pickups')
    t=lambda a,b:(TR[0],TR[1]+(TR[3]-TR[1])*a,TR[2],TR[1]+(TR[3]-TR[1])*b); box(M,383,894,478,934,FACE-.02,lambda y:.42+.22*(y-894)/40,t(0,.52),taper=.03,side=DARK); box(M,393,931,466,972,FACE-.02,lambda y:.62-.1*(y-931)/41,t(.52,1),taper=.05,side=DARK)
    tube(M,[(X(470),.4,Z(922)),(X(471),.86,Z(945)),(X(480),.95,Z(1014)),(X(514),.72,Z(1076))],[.12,.1,.09,.12],MET); mark('tremolo')
    for x,y in((497,966),(521,1007),(545,1048)): drum(M,x,y,.56,FACE-.02,.52,8,KN,KS,.86)
    mark('knobs'); drum(M,595,1174,.22,FACE-.02,.16,6,JACK,MET,.9); drum(M,551,734,.26,FACE-.02,.34,6,STRAP,(446,468,476,474),.95); mark('jack and strap button')
    p,n,uv,f=(np.array(a,'f4') for a in(M.p,M.n,M.u,M.f)); f=f.astype('i4'); n/=np.linalg.norm(n,axis=1,keepdims=True)
    # every face turned as Rock Band's are
    c=np.cross(p[f[:,1]]-p[f[:,0]],p[f[:,2]]-p[f[:,0]]); w=(c*n[f].mean(1)).sum(1)*TURN<0; f[w]=f[w][:,::-1]; q=NS(v=np.zeros(len(p),[('p','f4',3),('n','f4',3),('uv','f4',2)]),f=f); q.v['p'],q.v['n'],q.v['uv']=p,n,uv; q.count=C; return q
TURN=1
def strings():
    L=[]
    for i in range(6):
        a=i/5-.5; n=(X(428+a*34),.80,Z(268)); b=(X(428+a*52),.80,Z(912)); w=.045-.005*i; L.append((n,b,w)); j=(2,1,0,3,4,5)[i]; x,y=POSTS[j]; L.append((n,(X(x),HTOP(y)+.25,Z(y)),w)) # thick side is the left as you look at it
    return L
K=3; OX,OY,CW,CH=200,30,460,1230 # the painting: photo dots, three times as fine
def layer(f,blur=0,mode='L'):
    im=Image.new(mode,(CW*K,CH*K)); d=ImageDraw.Draw(im); f(d,lambda P:[((x-OX)*K,(y-OY)*K) for x,y in P]); im=im.filter(ImageFilter.GaussianBlur(blur*K)) if blur else im; return np.asarray(im).astype('f4')/255
c=lambda *v:np.array(v,'f4')/255
def rough(seed,*w): # cloudy noise of the canvas's size, about -1..1
    r=np.random.default_rng(seed); o=0
    for n,a in w: o=o+a*np.asarray(Image.fromarray(r.normal(0,1,(max(2,CH*n//CW),n)).astype('f4')).resize((CW*K,CH*K),Image.BICUBIC))
    return o
def crooked(P,seed,amp=2.2): # lightning never runs straight
    r=np.random.default_rng(seed); o=[P[0]]
    for a,b in zip(P,P[1:]):
        L=np.hypot(b[0]-a[0],b[1]-a[1]); n=max(1,int(L/7))
        for j in range(1,n): t=j/n; k=r.uniform(-amp,amp); o.append((a[0]+(b[0]-a[0])*t-(b[1]-a[1])/L*k,a[1]+(b[1]-a[1])*t+(b[0]-a[0])/L*k))
        o.append(b)
    return o
BOLTS=[([(388,908),(372,921),(367,940),(356,962),(352,985),(340,1010),(333,1040),(325,1065),(318,1090),(297,1115),(290,1145),(283,1160),(262,1180),(248,1205),(236,1230)],2.8),([(327,1066),(310,1067),(299,1076)],1.6),([(292,1136),(278,1139),(271,1148)],1.6),([(305,1104),(318,1112)],1.3),
 ([(356,962),(375,978),(400,990),(425,1003),(440,1018),(470,1025),(497,1045),(512,1060),(525,1080),(548,1090),(570,1112),(583,1135),(597,1155),(612,1180),(622,1208)],2.7),([(420,1000),(440,994)],1.4),([(470,1027),(478,1050),(491,1068)],1.6),([(490,1042),(500,1062)],1.4),
 ([(456,846),(470,825),(492,806),(508,785),(520,760)],2.1),([(472,862),(497,840),(520,820),(533,795),(545,775),(560,755),(578,715)],2.5),([(497,840),(515,842),(524,855)],1.7),([(515,842),(527,836)],1.3),([(353,752),(362,775),(380,795),(394,812)],2.0),([(368,783),(386,790)],1.4)]
def paint(size=512):
    n1,n2=rough(1,(14,.6),(40,.4),(130,.3)),rough(2,(40,.5),(120,.5),(400,.4)); fine=rough(3,(300,.6),(690,.6))[...,None]; mix=lambda a,b,m:a*(1-(m[...,None] if m.ndim==2 else m))+b*(m[...,None] if m.ndim==2 else m); hard=lambda m,e=.08:np.clip((m-.5)/e+.5,0,1)
    blue=c(8,88,146)
    # front: blue, with smoke down its thick side
    f=np.ones((CH*K,CW*K,3),'f4')*blue*(1+.05*n1[...,None])
    smoke=layer(lambda d,p:d.polygon(p([(325,735),(402,700),(404,770),(400,850),(392,905),(356,962),(340,1015),(304,1110),(262,1180),(225,1250),(200,1250),(200,1180),(330,880)]),fill=255),14); f=mix(f,c(15,16,22),np.clip(smoke*1.1,0,1)*.95)
    inner=layer(lambda d,p:d.polygon(p([(352,1010),(392,1050),(345,1125),(262,1235),(250,1215),(305,1120)]),fill=255),9); f=mix(f,c(16,30,62),inner*.62)
    glow=layer(lambda d,p:[d.line(p(crooked(P,i)),fill=255,width=int(w*6.2*K),joint='curve') for i,(P,w) in enumerate(BOLTS)],8.5); f=mix(f,c(104,146,146),np.clip(glow*(.74+.16*n1),0,1)); near=layer(lambda d,p:[d.line(p(crooked(P,i)),fill=255,width=int(w*1.7*K),joint='curve') for i,(P,w) in enumerate(BOLTS)],2.0); f=mix(f,c(176,204,176),near*.55)
    core=layer(lambda d,p:[d.line(p(crooked(P,i)),fill=255,width=max(2,int(w*.78*K)),joint='curve') for i,(P,w) in enumerate(BOLTS)],.35); f=mix(f,c(238,234,196),core*.95)
    # worn through to the wood
    wood=c(122,70,50)*(1+.05*fine+.07*n1[...,None])
    def worn(img,poly,seed,chips=(),edge=1.0,col=wood):
        m=layer(lambda d,p:[d.polygon(p(P),fill=255) for P in chips],1.6) if chips else np.zeros((CH*K,CW*K),'f4'); m=hard(np.clip(m+.16*n2*(m>.02),0,1),.12); ring=np.clip(m*1.0-0,0,1)
        ins=layer(lambda d,p:d.polygon(p(poly),fill=255),2.6); rim=np.clip(1-ins,0,1)*2; e=np.clip((rim*edge+.42*n1+.25*n2-1.02)/.12,0,1); d2=np.clip((rim*edge+.42*n1+.25*n2-.90)/.1,0,1); img=mix(img,c(24,22,26),d2*.75); return mix(img,col,np.maximum(e,ring))
    patch=[(364,812),(357,806),(358,799),(368,801),(371,790),(380,791),(384,800),(400,803),(404,815),(402,836),(393,842),(383,834),(379,820),(369,818)]
    f=worn(f,BODY,4,[patch,[(480,872),(487,870),(486,882),(481,884)],[(443,978),(447,977),(446,983)],[(300,1108),(303,1104),(304,1113)]])
    scr=layer(lambda d,p:[d.line(p(P),fill=255,width=2) for P in([(262,1140),(278,1124)],[(270,1150),(281,1138)],[(556,800),(572,785)],[(548,806),(558,798)],[(334,1088),(342,1080)],[(240,1190),(246,1181)])],.2); f=mix(f,c(150,160,165),scr*.7)
    # four painted faces with wild black hair, as a sticker
    F=[(377,996,0),(398,1026,1),(370,1045,2),(350,1063,3)]
    rg=np.random.default_rng(12); locks=[]
    for x,y,k in F: # long hair: a cap round each face, locks hanging and flying off it
        locks.append([(x+12*np.cos(a)*(1.02+.10*np.sin(3*a+k)),y-1+13*np.sin(a)) for a in np.linspace(0,2*np.pi,20,endpoint=False)])
        for a in (np.array([-.5,.15,.75,2.35,3.0,3.6]) if k!=1 else np.array([-.9,-.35,.2,.8])): L=rg.uniform(15,20); q=a+rg.uniform(-.15,.15); locks.append([(x+10*np.cos(q-.32),y+10*np.sin(q-.32)),(x+L*np.cos(q+.12),y+L*np.sin(q+.12)+2),(x+10*np.cos(q+.32),y+10*np.sin(q+.32))])
    hair=layer(lambda d,p:[d.polygon(p(P),fill=255) for P in locks]+[d.line(p([(x,y) for x,y,_ in F]),fill=255,width=17*K)],.3); f=mix(f,c(14,13,15),hair)
    def faces(d,p):
        e=lambda x,y,a,b,col:d.ellipse(p([(x-a,y-b),(x+a,y+b)]),fill=col)
        for x,y,k in F:
            e(x,y,8.4,9.6,(232,228,222)); red=(168,30,34); bk=(18,16,18); si=(150,156,166)
            for s in(-1,1):
                if k==0: d.polygon(p([(x+s*1.5,y-1),(x+s*4,y-6),(x+s*7.5,y-2),(x+s*4,y+1.5)]),fill=si)
                elif k==1: d.polygon(p([(x+s*1,y-2),(x+s*3,y-7),(x+s*7.5,y-6),(x+s*6,y-1),(x+s*3,y)]),fill=bk)
                elif k==2: e(x+s*3.6,y-2,2.7,2.7,(30,60,40) if s<0 else bk)
                else: d.polygon(p([(x+s*3.6,y-6.5),(x+s*6.4,y-2),(x+s*3.6,y+2),(x+s*1.2,y-2)]),fill=bk) if s>0 else e(x-3.6,y-2,1.6,1.6,bk)
                e(x+s*3.6,y-2,1,1,(235,235,235))
            e(x,y+5.2,2.8,1.4,red if k!=2 else bk)
    im=layer(faces,.25,'RGB'); on=layer(lambda d,p:[d.ellipse(p([(x-8.4,y-9.6),(x+8.4,y+9.6)]),fill=255) for x,y,_ in F],.2); f=mix(f,im,on)
    # soft dark round what stands on it, the jack's plate and its three screws
    sh=layer(lambda d,p:[d.rectangle(p([(a-1,b),(e+3,g+3)]),fill=255) for a,b,e,g in((382,744,476,791),(383,845,475,890),(382,894,478,934),(393,931,466,972))]+[d.ellipse(p([(x-14,y-13),(x+16,y+17)]),fill=255) for x,y in((497,966),(521,1007),(545,1048))],2.5); f=mix(f,c(8,10,14),sh*.7)
    f=mix(f,c(20,20,22),layer(lambda d,p:d.ellipse(p([(577,1156),(613,1192)]),fill=255),.5)); f=mix(f,c(190,190,192),layer(lambda d,p:[d.ellipse(p([(x-2.2,y-2.2),(x+2.2,y+2.2)]),fill=255) for x,y in((595,1160),(583,1181),(607,1181))],.3))
    # back: plain blue, seen through the front's plan (its left is the player's right), covers, screws, belt wear
    b=np.ones_like(f)*blue*.96*(1+.05*n1[...,None]); b=worn(b,BODY,5,[[(352,770),(366,762),(380,790),(384,850),(372,900),(352,905),(346,870),(362,840),(354,800)],[(410,735),(446,735),(440,748),(416,750)]],1.12)
    plates=[[(391,800),(462,800),(462,930),(391,930)],[(478,932),(512,925),(566,1060),(556,1086),(530,1080)],[(536,742),(560,712),(578,712),(570,745),(546,768)]]; b=mix(b,c(8,9,12),layer(lambda d,p:[d.line(p(P+P[:1]),fill=255,width=4*K,joint='curve') for P in plates],1)*.8); b=mix(b,c(25,25,28)*(1+.1*fine),layer(lambda d,p:[d.polygon(p(P),fill=255) for P in plates],.4))
    b=mix(b,c(170,170,172),layer(lambda d,p:[d.ellipse(p([(x-1.8,y-1.8),(x+1.8,y+1.8)]),fill=255) for x,y in((396,805),(457,805),(396,865),(457,865),(396,925),(457,925),(486,936),(508,931),(558,1078),(533,1074),(540,745),(572,716),(550,762))],.2)); b=mix(b,c(150,150,152),layer(lambda d,p:d.ellipse(p([(424,725),(432,733)]),fill=255),.3))
    # headstock: black, cream wings with his writing on them, tips knocked back to wood
    h=np.ones_like(f)*c(15,15,18)*(1+.1*n1[...,None])
    L=[(387,80),(389,92),(393,103),(399,113),(407,122),(417,129),(428,132)]; I=[(387,80),(396,97),(406,107),(416,117),(424,125),(428,127)]
    wing=[(x,y) for x,y in L]+[(856-x,y) for x,y in L[-2::-1]]+[(856-x,y) for x,y in I[1:-1]]+[(428,127)]+I[-2:0:-1]
    L2=[(384,74),(381,84),(386,87),(383,95),(388,98),(386,106),(392,108),(391,116),(398,117),(399,125),(406,125),(410,132),(417,131),(428,138)]; I=[(384,74),(395,92),(405,105),(416,117),(428,125)]
    wing=L2+[(856-x,y) for x,y in L2[-2::-1]]+[(856-x,y) for x,y in I[1:-1]]+[(428,125)]+I[-2:0:-1]
    h=mix(h,c(236,226,190),hard(layer(lambda d,p:d.polygon(p(wing),fill=255),.4),.4)); quill=layer(lambda d,p:[d.line(p([(a+s*0 if s==1 else 856-a,b),(e if s==1 else 856-e,g)]),fill=255,width=int(.9*K)) for s in(1,-1) for a,b,e,g in((386,87,393,95),(388,98,398,103),(392,108,403,110),(399,117,410,117))],.2); h=mix(h,c(120,110,90),quill*.8)
    mark=lambda P:P+[(856-x,y) for x,y in P] # the marker words, too small to read at this size: strokes along both wings
    rq=np.random.default_rng(3); st=[(390+t*30+rq.uniform(-1,1),88+t*36-3*np.sin(t*np.pi)) for t in np.linspace(.05,1,11)]
    h=mix(h,c(26,22,24),layer(lambda d,p:[d.line(p([(x+rq.uniform(-2,0),y-2.6),(x+rq.uniform(0,2),y+2.2)]),fill=255,width=int(1.0*K)) for x,y in mark(st)],.2)*.85)
    bell=[(418,250),(418,232),(421,207),(428,190),(435,207),(438,232),(438,250)]; h=mix(h,c(70,70,74),layer(lambda d,p:d.line(p(bell+bell[:1]),fill=255,width=2*K),.4)); h=mix(h,c(34,34,38),layer(lambda d,p:d.polygon(p(bell),fill=255),.3))
    h=mix(h,c(120,120,124),layer(lambda d,p:[d.ellipse(p([(x-8,y-8),(x+8,y+8)]),fill=255) for x,y in POSTS],.4)); h=mix(h,c(196,196,198),layer(lambda d,p:[d.ellipse(p([(x-6.4,y-6.4),(x+6.4,y+6.4)]),fill=255) for x,y in POSTS],.4))
    tips=[[(350,40),(370,40),(372,55),(364,62),(358,58),(352,74)],[(500,40),(481,40),(482,54),(489,60),(493,70),(498,64)]]; h=worn(h,HEAD,6,tips,1.05); hb=worn(np.ones_like(f)*blue*.94*(1+.05*n1[...,None]),HEAD,7,tips,1.05)
    hb=mix(hb,c(120,120,124),layer(lambda d,p:[d.rounded_rectangle(p([(x-10,y-9),(x+10,y+9)]),4*K,fill=255) for x,y in POSTS],.4)); hb=mix(hb,c(188,188,192),layer(lambda d,p:[d.rounded_rectangle(p([(x-8,y-7),(x+8,y+7)]),3*K,fill=255) for x,y in POSTS],.6))
    # onto the one picture
    Q=2; t=np.zeros((T*Q,T*Q,3),'f4')+.1; yy,xx=(np.mgrid[0:T*Q,0:T*Q]+.5)/Q
    def put(img,g,r):
        im=Image.fromarray((np.clip(img,0,1)*255).astype('u1')); s=g[2]*Q; im=im.resize((int(CW*s),int(CH*s)),Image.LANCZOS); a=np.asarray(im).astype('f4')/255; u=((xx-g[0])/g[2]-OX)*s*im.width/(CW*s); v=((yy-g[1])/g[2]-OY)*s*im.height/(CH*s); on=(xx>=r[0])&(xx<r[2])&(yy>=r[1])&(yy<r[3]); t[on]=a[np.clip(v,0,im.height-1).astype(int),np.clip(u,0,im.width-1).astype(int)][on]
    put(f,FR,(0,0,242,346)); put(b,BK,(242,0,512,346)); put(h,HF,(0,346,107,512)); put(hb,HB,(107,346,214,512))
    # parts, each drawn in its own box at 8 to the dot
    def part(B,f,blur=0):
        q=8; w,hh=B[2]-B[0],B[3]-B[1]; im=Image.new('RGB',(w*q,hh*q)); f(ImageDraw.Draw(im),w*q,hh*q); im=im.filter(ImageFilter.GaussianBlur(blur*q)) if blur else im; t[B[1]*Q:B[3]*Q,B[0]*Q:B[2]*Q]=np.asarray(im.resize((w*Q,hh*Q),Image.LANCZOS)).astype('f4')/255
    r=np.random.default_rng(9)
    def board(d,w,hh):
        d.rectangle((0,0,w,hh),fill=(74,42,34))
        for _ in range(900): x,y=r.integers(0,w),r.integers(0,hh); k=r.integers(-14,12); d.line((x,y,x+r.integers(60,260),y+r.integers(-1,2)),fill=(74+k,42+k,34+k),width=int(r.integers(1,5)))
        sc=(935-268)/485*w; fr=[sc*(1-2**(-n/12)) for n in range(23)]; e=hh*.045
        for n in range(1,23): d.line((fr[n]+3,0,fr[n]+3,hh),fill=(38,24,22),width=6); d.line((fr[n],0,fr[n],hh),fill=(196,196,192),width=9)
        for n in(3,5,7,9,12,15,17,19,21):
            for y in((.5,) if n!=12 else (.27,.73)): x=(fr[n]+fr[n-1])/2; d.ellipse((x-14,y*hh-14,x+14,y*hh+14),fill=(230,226,214))
        d.rectangle((0,0,w,e),fill=(222,208,164)); d.rectangle((0,hh-e,w,hh),fill=(222,208,164))
    part(BOARD,board)
    def back(d,w,hh):
        B=tuple(int(v*255*.94) for v in blue); d.rectangle((0,0,w,hh),fill=B); a=[(x,hh*(.36+.05*np.sin(x/90)+.03*np.sin(x/23))) for x in range(0,w+20,20)]; z=[(x,hh*(.64+.05*np.sin(x/70+2)+.03*np.sin(x/19))) for x in range(w+20,-20,-20)]; P=a+z; P=[p for p in P if w*.05<p[0]<w*.80]; P=[(x,hh/2+(y-hh/2)*np.clip(min(x-w*.05,w*.8-x)/(w*.10),0,1)**.6) for x,y in P]; d.line(P+P[:1],fill=(26,30,38),width=14); d.polygon(P,fill=(140,82,54)); d.rectangle((0,0,w,hh*.10),fill=(222,208,164)); d.rectangle((0,hh*.90,w,hh),fill=(222,208,164))
    part(BACK,back,.25)
    def pickup(cream):
        def g(d,w,hh):
            d.rectangle((0,0,w,hh),fill=(17,17,19)); d.rectangle((0,0,w,hh),outline=(58,58,62),width=6)
            for x in(.055,.945): d.ellipse((x*w-13,hh/2-13,x*w+13,hh/2+13),fill=(170,170,172)); d.line((x*w-9,hh/2,x*w+9,hh/2),fill=(40,40,40),width=5)
            x0,x1=.12*w,.88*w; tx=lambda i:w*(.5+(i/5-.5)*.56)
            if cream:
                d.rounded_rectangle((x0,.12*hh,x1,.47*hh),30,fill=(30,30,33)); d.rounded_rectangle((x0,.52*hh,x1,.88*hh),30,fill=(233,218,170))
                for i in range(6): d.ellipse((tx(i)-13,.30*hh-13,tx(i)+13,.30*hh+13),fill=(176,176,178)); d.ellipse((tx(i)-11,.70*hh-11,tx(i)+11,.70*hh+11),fill=(90,84,74))
            else:
                for a in(.12,.52): d.rounded_rectangle((x0,a*hh,x1,(a+.36)*hh),26,fill=(33,33,36)); d.rounded_rectangle((x0+40,(a+.13)*hh,x1-40,(a+.23)*hh),14,fill=(112,112,116))
        return g
    part(PN,pickup(True)); part(PB,pickup(False))
    def trem(d,w,hh):
        m=int(.52*hh); d.rectangle((0,0,w,hh),fill=(30,29,31)); d.rectangle((0,0,w,m-10),outline=(92,90,92),width=7)
        for x in(.06,.94): d.ellipse((x*w-20,.09*hh-20,x*w+20,.09*hh+20),fill=(120,118,118)); d.line((x*w-12,.09*hh,x*w+12,.09*hh),fill=(20,20,20),width=7)
        for i in range(6):
            x=w*(.5+(i/5-.5)*.62); a=w*.052; d.rounded_rectangle((x-a,.07*hh,x+a,m-16),10,fill=(74,71,72),outline=(14,14,15),width=6); d.rectangle((x-a*.5,.12*hh,x+a*.5,.22*hh),fill=(150,147,146)); d.ellipse((x-13,.28*hh-13,x+13,.28*hh+13),fill=(168,164,160)); d.ellipse((x-6,.28*hh-6,x+6,.28*hh+6),fill=(18,18,18)); d.rectangle((x-a*.4,.36*hh,x+a*.4,.47*hh),fill=(120,96,70))
            x=w*(.5+(i/5-.5)*.80); d.rounded_rectangle((x-w*.055,m+14,x+w*.055,.80*hh),12,fill=(66,64,66),outline=(12,12,13),width=6); d.ellipse((x-w*.052,.80*hh,x+w*.052,.97*hh),fill=(124,104,84)); d.ellipse((x-w*.022,.85*hh,x+w*.022,.92*hh),fill=(20,18,18))
    part(TR,trem)
    def knob(d,w,hh):
        d.rectangle((0,0,w,hh),fill=(16,16,18)); m=w/2
        for k in range(11): a=np.radians(120+k*30); d.line((m+m*.70*np.cos(a),m+m*.70*np.sin(a),m+m*.93*np.cos(a),m+m*.93*np.sin(a)),fill=(226,224,216),width=15)
        d.ellipse((m*.42,m*.42,w-m*.42,w-m*.42),fill=(26,26,29)); d.ellipse((m*.62,m*.56,m*1.2,m*1.1),fill=(58,58,64))
    part(KN,knob); part(KS,lambda d,w,hh:[d.rectangle((0,0,w,hh),fill=(20,20,22))]+[d.line((x,0,x,hh),fill=(52,52,56),width=5) for x in range(0,w,20)])
    def metal(d,w,hh): [d.line((0,y,w,y),fill=tuple(int(v) for v in np.array([206,206,210])*(.72+.34*np.sin(y/hh*np.pi)))) for y in range(hh)]
    part(MET,metal); part(DARK,lambda d,w,hh:[d.rectangle((0,0,w,hh),fill=(24,24,26)),d.rectangle((0,0,w,hh*.2),fill=(62,62,66))])
    def button(d,w,hh): d.rectangle((0,0,w,hh),fill=(176,148,84)); d.ellipse((w*.1,hh*.1,w*.9,hh*.9),fill=(222,198,132)); d.ellipse((w*.33,hh*.33,w*.67,hh*.67),fill=(120,98,56)); d.line((w*.38,hh*.5,w*.62,hh*.5),fill=(50,40,26),width=9)
    part(STRAP,button)
    def jack(d,w,hh): d.rectangle((0,0,w,hh),fill=(150,150,152)); d.ellipse((w*.08,hh*.08,w*.92,hh*.92),fill=(212,212,214)); d.ellipse((w*.3,hh*.3,w*.7,hh*.7),fill=(14,14,15))
    part(JACK,jack)
    def clamp(d,w,hh):
        d.rectangle((0,0,w,hh),fill=(24,24,27))
        for i in range(3): x=w*(i+.5)/3; d.rounded_rectangle((x-w*.145,hh*.08,x+w*.145,hh*.92),14,fill=(52,52,56),outline=(12,12,13),width=5); d.ellipse((x-17,hh*.5-17,x+17,hh*.5+17),fill=(150,150,153)); d.ellipse((x-8,hh*.5-8,x+8,hh*.5+8),fill=(14,14,14))
    part(CLAMP,clamp); part(WOOD,lambda d,w,hh:[d.rectangle((0,0,w,hh),fill=(120,72,48)),d.rectangle((0,0,w,hh*.45),fill=(74,42,34))])
    im=Image.fromarray((np.clip(t,0,1)*255).astype('u1')).resize((size,size),Image.LANCZOS); return np.asarray(im).astype('f4')/255
if __name__=='__main__':
    import rbany; q=rbany.main('kingv03'); p=q.v['p'][q.f]; c=np.cross(p[:,1]-p[:,0],p[:,2]-p[:,0]); print('RB2 turn',np.sign((c*q.v['n'][q.f].mean(1)).sum(1)).mean()); m=model(); print(m.count,'triangles',len(m.f),'points',len(m.v),'box',m.v['p'].min(0).round(1),m.v['p'].max(0).round(1),'uv',m.v['uv'].min(0),m.v['uv'].max(0))
