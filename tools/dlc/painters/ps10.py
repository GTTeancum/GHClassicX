"""Paul Stanley's Ibanez, built from nothing: traced from a straight front photo, painted by hand. Two finishes: black, bound in white
(the PS10), and set with crystals (the PS1DM). python ps10.py counts it"""
import os,sys; os.environ.setdefault('DLC_WORK',os.getcwd()); sys.path[:0]=[os.path.dirname(os.path.abspath(__file__)),os.path.dirname(os.path.dirname(os.path.abspath(__file__)))]
import numpy as np; from types import SimpleNamespace as NS; from PIL import Image,ImageDraw,ImageFont,ImageFilter
from dean import Mesh,ears,inset,box,drum,tube,layer,rough,X,Z,S,OX,OY,CW,CH,K,T
G=.3524 # the photo's dots to the Dean's plan, so that the scale length is the same: nut at 268, bridge at 912, middle at 428
b_=lambda P:[(428+(x-468)*G,268+(y+880)*G) for x,y in P]; h_=lambda P:[(428+(x/2-218)*G,268+(y/2-620)*G) for x,y in P] # as measured on the photo's body, on its headstock
BODY=b_([(387,262),(340,288),(250,324),(160,360),(100,385),(78,402),(71,430),(85,475),(110,540),(140,602),(166,655),(181,710),(186,760),(182,815),(165,870),(135,930),(100,992),(65,1065),(35,1130),(13,1200),(4,1260),(6,1310),(20,1350),(47,1386),(88,1418),(150,1445),(230,1474),(320,1504),(400,1535),(461,1569),(471,1546),(484,1518),(507,1494),(548,1470),(620,1445),(720,1411),(800,1381),(865,1350),(905,1314),(928,1265),(934,1200),(927,1150),(905,1075),(875,1000),(840,920),(800,830),(768,745),(751,685),(750,640),(764,580),(790,520),(830,438),(870,350),(905,270),(940,190),(960,142),(965,112),(953,92),(925,82),(888,88),(845,110),(802,146),(771,180),(766,203),(786,212),(800,226),(803,252),(790,290),(756,340),(712,384),(672,414),(640,427),(610,427),(580,413),(559,385),(549,350),(545,300)])
HEAD=h_([(308,1236),(303,1200),(283,1155),(240,1112),(187,1081),(196,1045),(204,980),(226,850),(247,720),(271,580),(291,460),(311,350),(335,190),(351,95),(374,66),(405,62),(436,70),(470,50),(508,10),(540,1),(563,8),(571,40),(571,200),(578,350),(590,480),(612,610),(640,750),(670,860),(701,957),(650,1013),(603,1078),(570,1150),(556,1200),(552,1236)])
GUARD=b_([(588,466),(640,480),(656,506),(775,795),(798,900),(794,917),(780,924),(592,880)])
LEAF=b_([(403,1084),(400,1115),(380,1148),(398,1165),(402,1190),(397,1212),(425,1228),(435,1250),(430,1275),(455,1285),(471,1318),(487,1285),(512,1274),(507,1248),(518,1227),(546,1211),(541,1188),(545,1165),(562,1148),(543,1115),(540,1084)])
COVER=h_([(320,1226),(352,1060),(372,900),(383,803),(410,792),(436,803),(468,748),(494,729),(508,740),(509,900),(520,1080),(541,1226)])
POSTS=h_([(272,957),(315,706),(357,458),(512,370),(543,620),(600,860)]); BUTTONS=h_([(115,945),(160,695),(205,445),(685,372),(718,615),(772,858)]) # from the thickest string to the thinnest
KNOBS=b_([(687,968),(742,1110),(793,1254)]); SWITCH=b_([(186,466)])[0]
rect=lambda x0,y0,x1,y1:(*b_([(x0,y0)])[0],*b_([(x1,y1)])[0]); PICKUPS=rect(340,463,593,590),rect(338,752,592,877); BRIDGE=rect(335,918,598,980); TAIL=rect(343,1048,598,1088)
TILT=.21; HTOP=lambda y:.42+min(0,(y-258))*S*TILT; THICK=1.7; NUT=268; END=b_([(0,465)])[0][1]; SPAN=END-NUT; TREBLE=17,27.3 # half the strings' spread at nut and bridge
# where things lie on the picture: (left, top, picture dots per plan dot), and boxes for the parts
xs,ys=[p[0] for p in BODY],[p[1] for p in BODY]; q_=.795; FR=(4-min(xs)*q_,4-min(ys)*q_,q_); q3=.42; BK=(283-min(xs)*q3,3-min(ys)*q3,q3)
hx,hy=[p[0] for p in HEAD],[p[1] for p in HEAD]; q2=.71; HF=(434-min(hx)*q2,3-min(hy)*q2,q2); q4=.5; HB=(434-min(hx)*q4,171-min(hy)*q4,q4)
BOARD=(0,426,512,470); BACK=(2,474,510,492); PU=(282,230,402,290); BR=(282,294,402,324); TP=(282,328,402,348); KN=(282,352,322,392); KS=(282,396,322,404); MET=(326,352,356,392); DARK=(360,352,390,392); PEARL=(394,352,424,382); SW=(430,292,460,322); CREAM=(464,292,480,308); BLACK=(484,292,500,308); CHROME=(430,326,460,346)
mid=lambda B:((B[0]+B[2])/2,(B[1]+B[3])/2)
def slab(M,P,top,bot,fr,bk,bev,cream=0): # P goes round, in plan dots; its face from the front's picture, a cream band down its side, black below
    I,o=inset(P,bev/S); t=ears(P); at=lambda g,q:(g[0]+q[0]*g[2],g[1]+q[1]*g[2]); N=len(P); nn=lambda k,y:np.array([-o[k][0],y,-o[k][1]])/np.sqrt(1+y*y); pt=lambda q,y:(X(q[0]),y,Z(q[1]))
    a=[M.v(pt(I[k],top(I[k][1])),(0,1,0),at(fr,I[k])) for k in range(N)]; d=[M.v(pt(I[k],bot(I[k][1])),(0,-1,0),at(bk,I[k])) for k in range(N)]
    for q in t: M.tri(*(a[i] for i in q)); M.tri(*(d[i] for i in q))
    cr,bl=mid(CREAM),mid(BLACK); edge=lambda y,n,u:[M.v(pt(P[k],y(P[k][1])),nn(k,n),u) for k in range(N)]; e=[M.v(pt(I[k],top(I[k][1])),nn(k,1.2),cr) for k in range(N)]
    r=[e,edge(lambda y:top(y)-bev,.45,cr)]+([edge(lambda y:top(y)-cream,0,cr),edge(lambda y:top(y)-cream,0,bl)] if cream else [edge(lambda y:top(y)-bev,.3,bl)])+[edge(lambda y:bot(y)+bev,-.35,bl),[M.v(pt(I[k],bot(I[k][1])),nn(k,-1.5),bl) for k in range(N)]]
    for m,(p,q) in enumerate(zip(r,r[1:])):
        if m==(2 if cream else 1): continue # one place, two colours
        for k in range(N): j=(k+1)%N; M.quad(p[k],p[j],q[j],q[k])
def plate(M,P,lo,hi,g): # thin metal lying on a face
    t=ears(P); N=len(P); h=hi if callable(hi) else lambda y:hi; l=lo if callable(lo) else lambda y:lo; _,o=inset(P,.1)
    a=[M.v((X(x),h(y),Z(y)),(0,1,0),(g[0]+x*g[2],g[1]+y*g[2])) for x,y in P]
    for q in t: M.tri(*(a[i] for i in q))
    u=(MET[0]+15,MET[1]+20); r=[[M.v((X(x),f(y),Z(y)),(-o[k][0],.4,-o[k][1]),u) for k,(x,y) in enumerate(P)] for f in(h,l)]
    for k in range(N): j=(k+1)%N; M.quad(r[0][k],r[0][j],r[1][j],r[1][k])
def model(what='black'):
    M=Mesh(); C={}; mark=lambda n:C.__setitem__(n,len(M.f)-sum(C.values())); FACE=0.
    slab(M,BODY,lambda y:FACE,lambda y:FACE-THICK,FR,BK,.10,.42); mark('body'); slab(M,HEAD,HTOP,lambda y:HTOP(y)-.50,HF,HB,.05); mark('headstock')
    st=[(NUT,21.2),(NUT+SPAN*.33,24),(NUT+SPAN*.67,26.9),(END,29.6)]; prof=[(1,.56),(1,.30),(1,.24),(.86,-.18),(.42,-.52),(-.42,-.52),(-.86,-.18),(-1,.24),(-1,.30),(-1,.56)]; u=lambda y:(y-NUT)/SPAN; rings=[];tops=[]
    for y,w in st:
        deep=1+.12*u(y); tops.append([M.v((X(428-s*w),.56,Z(y)),(0,1,0),(BOARD[0]+1+(BOARD[2]-BOARD[0]-2)*u(y),(BOARD[1]+BOARD[3])/2-s*(BOARD[3]-BOARD[1]-2)/2)) for s in(1,-1)]); r=[]
        for k,(a,b) in enumerate(prof):
            n=np.array([a*(1 if k not in(4,5) else .5),0. if k in(0,1,2,7,8,9) else (-.5 if k in(3,6) else -1),0.]); n/=np.linalg.norm(n)
            r.append(M.v((X(428-a*w),b*(deep if b<0 else 1),Z(y)),tuple(n),mid(CREAM) if k in(0,1,8,9) else (BACK[0]+2+(BACK[2]-BACK[0]-4)*u(y),BACK[1]+1+(BACK[3]-BACK[1]-2)*(k-2)/5)))
        rings.append(r)
    for (a,b),(r,q) in zip(zip(tops,tops[1:]),zip(rings,rings[1:])): M.quad(a[0],a[1],b[1],b[0]); [M.quad(r[k],r[k+1],q[k+1],q[k]) for k in(0,2,3,4,5,6,8)]
    M.quad(*[M.v((X(428-s*29.6),y,Z(END)),(0,0,-1),mid(CREAM)) for s,y in((1,.56),(-1,.56),(-1,0),(1,0))]); mark('neck')
    c=mid(CREAM); box(M,428-21.5,NUT-6,428+21.5,NUT+1.5,.3,.70,(c[0]-4,c[1]-4,c[0]+4,c[1]+4),taper=.03); plate(M,COVER,HTOP,lambda y:HTOP(y)+.05,HF); mark('nut and rod cover')
    for (x,y),(bx,by) in zip(POSTS,BUTTONS):
        s=-1 if x<428 else 1; h=HTOP(y); drum(M,x,y,.24,h-.02,h+.10,8,MET,MET,1); drum(M,x,y,.13,h+.10,h+.44,5,MET,MET,.9); yb=h-.26; tube(M,[(X(x+s*6),yb,Z(y)),(X(bx-s*7),yb,Z(by))],.08,MET,3)
        a=[(-8,-6.2,.10),(-8,6.2,.10),(8,8.8,.13),(8,-8.8,.13)]; uv=lambda dx,dz:(PEARL[0]+15+dx*1.3*s,PEARL[1]+15+dz*1.3) # a pearl button, wider at its end
        for up in(1,-1): q=[M.v((X(bx+s*dx),yb+up*(t+.05),Z(by+dz)),(0,up,0),uv(dx,dz)) for dx,dz,t in a]; M.quad(*q)
        for i in range(4):
            p,q=a[i],a[(i+1)%4]; n=[(s,0,0),(0,0,-1),(-s,0,0),(0,0,1)][i]
            M.quad(*[M.v((X(bx+s*g[0]),yb+v*(g[2]+.05),Z(by+g[1])),n,uv(g[0]*.8,g[1]*.8)) for g,v in((p,1),(q,1),(q,-1),(p,-1))])
    mark('tuners')
    for p in PICKUPS: box(M,*p,FACE-.02,.36,PU,taper=.03,side=CHROME if what=='studs' else DARK)
    mark('pickups'); box(M,*BRIDGE,FACE-.02,.68,BR,taper=.05,side=MET); box(M,*TAIL,FACE-.02,.52,TP,taper=.05,side=MET); mark('bridge and tail')
    plate(M,GUARD,FACE-.02,.12,FR); plate(M,LEAF,FACE-.02,.06,FR); mark('guard and leaf')
    for x,y in KNOBS: drum(M,x,y,.53,FACE-.02,.46,10,KN,KS,.86)
    mark('knobs'); drum(M,*SWITCH,.36,FACE-.02,.09,8,SW,MET,.95); tube(M,[(X(SWITCH[0]),.05,Z(SWITCH[1])),(X(SWITCH[0]+3),.62,Z(SWITCH[1]-4))],[.07,.12],MET,4)
    x,y=b_([(492,1512)])[0]; tube(M,[(X(x),-.8,Z(y-1)),(X(x+4),-.8,Z(y+9)),(X(x+4.3),-.8,Z(y+10)),(X(x+5.5),-.8,Z(y+13))],[.10,.10,.24,.24],MET,6); mark('switch and strap button')
    p,n,uv,f=(np.array(a,'f4') for a in(M.p,M.n,M.u,M.f)); f=f.astype('i4'); n/=np.linalg.norm(n,axis=1,keepdims=True)
    c=np.cross(p[f[:,1]]-p[f[:,0]],p[f[:,2]]-p[f[:,0]]); w=(c*n[f].mean(1)).sum(1)<0; f[w]=f[w][:,::-1]; q=NS(v=np.zeros(len(p),[('p','f4',3),('n','f4',3),('uv','f4',2)]),f=f); q.v['p'],q.v['n'],q.v['uv']=p,n,uv; q.count=C; return q
def strings():
    L=[]
    for i in range(6):
        a=(i/5-.5)*2; w=.045-.005*i; n=(X(428+a*TREBLE[0]),.76,Z(NUT)); b=(X(428+a*TREBLE[1]),.80,Z(912)); t=(X(428+a*TREBLE[1]),.56,Z((TAIL[1]+TAIL[3])/2)); x,y=POSTS[i]; L+=[(n,b,w),(b,t,w),(n,(X(x),HTOP(y)+.32,Z(y)),w)]
    return L
c=lambda *v:np.array(v,'f4')/255
SHELL=np.array([(44,120,112),(120,176,150),(196,150,168),(36,74,92),(214,206,178),(92,120,78),(150,96,120),(30,44,52)],'f4')
def abalone(w,h,seed,cell=5): # broken shell: patches of green, pink and blue
    r=np.random.default_rng(seed); n=int(w*h/cell**2)+4; P=r.uniform(0,1,(n,2))*(w,h); from scipy.spatial import cKDTree
    yy,xx=np.mgrid[0:h,0:w]; d=r.normal(0,cell*.35,(2,h//4+2,w//4+2)); wob=[np.asarray(Image.fromarray(k.astype('f4')).resize((w,h),Image.BICUBIC)) for k in d]
    return SHELL[r.integers(0,len(SHELL),n)][cKDTree(P).query(np.stack([xx+wob[0],yy+wob[1]],-1).reshape(-1,2))[1]].reshape(h,w,3)/255
FONT='C:/Windows/Fonts/timesbi.ttf'
def paint(what='black',size=512):
    studs=what=='studs'; IV=c(240,236,222)
    mix=lambda a,b,m:a*(1-m[...,None])+b*m[...,None]; H,W=CH*K,CW*K; n1=rough(1,(9,.6),(24,.4)); poly=lambda P,b=.3:layer(lambda d,p:d.polygon(p(P),fill=255),b); shell=abalone(W,H,4,9)
    rng=lambda P,d:[tuple(v) for v in inset(P,d)[0]]; dots=lambda L,r,b=.25:layer(lambda d,p:[d.ellipse(p([(x-r,y-r),(x+r,y+r)]),fill=255) for x,y in L],b)
    yy,xx=np.mgrid[0:H,0:W]; gx,gy=xx/K+OX,yy/K+OY; black=c(9,9,11); sheen=np.exp(-((gx*.55+gy*.35-590+10*n1)/26)**2)*.8+np.exp(-((gx*.55+gy*.35-520)/60)**2)*.35
    chrome=lambda a,b_,k:(np.array([1,1,1.02])*(.62+.26*np.sin((gx*a+gy*b_)/k))[...,None]).astype('f4')
    # front: black, bound in cream, a line of shell inside that
    f=np.ones((H,W,3),'f4')*IV; f=mix(f,c(14,14,15),poly(rng(BODY,4.2)));
    if studs: # rows of cut crystals in a hexagon, each a bright ring, a dark table and a glint, on silver
        inside=poly(rng(BODY,6.6)); dx,dy=9.5,8.1; r=np.random.default_rng(5); at=[(256+dx*(i+.5*(j%2))+r.uniform(-.5,.5),598+dy*j+r.uniform(-.4,.4)) for j in range(70) for i in range(38)]; f=mix(f,c(200,201,204),inside); g=np.zeros((H,W,3),'f4')
        def draw(d,p):
            e=lambda x,y,a,col:d.ellipse(p([(x-a,y-a),(x+a,y+a)]),fill=col)
            for x,y in at:
                v=int(r.integers(-22,22)); k=int(r.integers(0,12)); e(x+.4,y+.7,4.7,(122,123,128)); e(x,y,4.4,(238+v//3,239+v//3,241+v//3)); e(x+.2,y+.4,3.0,(178+v,179+v,184+v)); e(x,y,1.9,(98+v,99+v,106+v)); a=r.uniform(-2.6,-.6); e(x+2.5*np.cos(a),y+2.5*np.sin(a),1.15,(255,255,255))
                if k<2: e(x-1.2,y+1.4,1.0,((150,190,235),(235,190,160))[k])
        f=mix(f,layer(draw,.12,'RGB'),inside)
    else: f=mix(f,shell*1.05,poly(rng(BODY,5.0))); f=mix(f,c(14,14,15),poly(rng(BODY,7.6))); f=mix(f,black+sheen[...,None]*c(26,27,32),poly(rng(BODY,8.2)))
    boxes=[*PICKUPS,BRIDGE,TAIL]; f=mix(f,c(2,2,3),layer(lambda d,p:[d.rectangle(p([(a-2,b),(e+3,g+4)]),fill=255) for a,b,e,g in boxes],2)*(.45 if studs else .8))
    f=mix(f,chrome(.25,1,46),poly(GUARD,.2)); f=mix(f,chrome(.3,1,30),poly(LEAF,.2)); sc=b_([(609,492),(684,842),(421,1146),(517,1146),(470,1268)]); f=mix(f,c(70,70,74),dots(sc,3.4)); f=mix(f,c(236,236,238),dots(sc,2.3))
    # back: black, two covers with their screws; it is seen through the front's plan
    b=np.ones_like(f)*(black+sheen[...,None]*c(26,27,31)); ro,(e0,e1)=b_([(208,455)])[0],b_([(721,915),(805,1258)])
    for r,col in((29,c(48,48,52)),(27.6,c(19,19,21))): b=mix(b,col,dots([ro],r))
    for r,col in((26,c(48,48,52)),(24.6,c(19,19,21))): b=mix(b,col,layer(lambda d,p:(d.line(p([e0,e1]),fill=255,width=int(2*r*K)),[d.ellipse(p([(x-r,y-r),(x+r,y+r)]),fill=255) for x,y in(e0,e1)]),.25))
    b=mix(b,c(190,190,194),dots([(ro[0]+21*np.cos(a),ro[1]+21*np.sin(a)) for a in(-1.57,.52,2.62)]+[(e0[0]-12,e0[1]-12),(e0[0]+16,e0[1]+8),(e1[0]-16,e1[1]-8),(e1[0]+12,e1[1]+12)],2.4)); neckbolt=b_([(500,330)]); b=mix(b,c(200,200,204),dots(neckbolt,5)); b=mix(b,c(60,60,64),dots(neckbolt,2.4))
    # headstock: black with a thin cream edge, the name in shell, a chrome cover with his name written on it
    h=np.ones_like(f)*c(206,202,188); h=mix(h,black,poly(rng(HEAD,1.15)))
    L=850; im=Image.new('L',(L,300)); d=ImageDraw.Draw(im); ft=ImageFont.truetype(FONT,250); d.text((L/2,150),'Ibanez',font=ft,fill=255,anchor='mm',stroke_width=7); bb=im.getbbox(); im=im.crop(bb).rotate(90,expand=True)
    (x0,y0),(x1,y1)=h_([(388,348),(468,606)]); (x0,y0,x1,y1)=[int(v) for v in((x0-OX)*K,(y0-OY)*K,(x1-OX)*K,(y1-OY)*K)]; m=np.zeros((H,W),'f4'); m[y0:y1,x0:x1]=np.asarray(im.resize((x1-x0,y1-y0),Image.LANCZOS))/255.; h=mix(h,c(222,228,220)*.72+shell*.3,m)
    h=mix(h,(chrome(.4,1,34)*.35+c(196,197,202)*.72),poly(COVER,.2)); ink=[h_(P) for P in([(440,1150),(415,1155),(402,1125),(440,1100),(470,1112),(400,1085),(385,1050),(480,1075)],[(400,1062),(462,1040),(392,1020),(455,1000),(400,985),(452,968),(410,945),(440,925),(462,945)],[(395,1030),(478,985)],[(462,890),(474,965)],[(436,922),(502,912)],[(480,1010),(490,1040),(470,1020),(496,1020),(476,1042)])]
    h=mix(h,c(24,24,30),layer(lambda d,p:[d.line(p(P),fill=255,width=3,joint='curve') for P in ink],.25)); h=mix(h,c(70,70,74),dots(h_([(338,1212),(518,1212)]),1.8))
    hb=np.ones_like(f)*black; hb=mix(hb,c(120,120,124),dots(POSTS,9.5)); hb=mix(hb,c(204,204,208),dots(POSTS,8)); hb=mix(hb,c(120,120,124),dots(POSTS,3))
    Q=2; t=np.zeros((T*Q,T*Q,3),'f4')+black; vv,uu=(np.mgrid[0:T*Q,0:T*Q]+.5)/Q
    def put(img,g,r):
        im=Image.fromarray((np.clip(img,0,1)*255).astype('u1')); s=g[2]*Q; im=im.resize((int(CW*s),int(CH*s)),Image.LANCZOS); a=np.asarray(im).astype('f4')/255; u=((uu-g[0])/g[2]-OX)*s; v=((vv-g[1])/g[2]-OY)*s; on=(uu>=r[0])&(uu<r[2])&(vv>=r[1])&(vv<r[3]); t[on]=a[np.clip(v,0,im.height-1).astype(int),np.clip(u,0,im.width-1).astype(int)][on]
    put(f,FR,(0,0,279,425)); put(b,BK,(279,0,430,228)); put(h,HF,(430,0,512,168)); put(hb,HB,(430,168,512,290))
    def part(B,f):
        q=8; w,hh=B[2]-B[0],B[3]-B[1]; im=Image.new('RGB',(w*q,hh*q)); f(ImageDraw.Draw(im),w*q,hh*q,im); t[B[1]*Q:B[3]*Q,B[0]*Q:B[2]*Q]=np.asarray(im.resize((w*Q,hh*Q),Image.LANCZOS)).astype('f4')/255
    r=np.random.default_rng(9)
    def board(d,w,hh,im):
        d.rectangle((0,0,w,hh),fill=(30,25,24))
        for _ in range(900): x,y=r.integers(0,w),r.integers(0,hh); k=int(r.integers(-9,10)); d.line((x,y,x+r.integers(60,260),y),fill=(30+k,25+k,24+k),width=int(r.integers(1,5)))
        sc=644/SPAN*w; fr=[sc*(1-2**(-n/12)) for n in range(23)]; ab=Image.fromarray((np.clip(abalone(w//4,hh//4,8,9)*1.1,0,1)*255).astype('u1')).resize((w,hh))
        def inlay(x0,x1,y0,y1,lean,part_): # pearl, a leaning band of shell across its middle; y runs across the neck
            d.rectangle((x0,y0,x1,y1),fill=(226,228,226)); m=Image.new('L',(w,hh)); a=(y0+y1)/2; k=(y1-y0)*part_/2; ImageDraw.Draw(m).polygon([(x0,a-k-lean),(x1,a-k+lean),(x1,a+k+lean),(x0,a+k-lean)],fill=255); im.paste(ab,(0,0),m)
        for n in range(1,23): d.line((fr[n]+3,0,fr[n]+3,hh),fill=(12,10,10),width=8); d.line((fr[n],0,fr[n],hh),fill=(200,200,196),width=9)
        for n in(1,3,5,7,9,12,15):
            g=fr[n]-fr[n-1]; m=(fr[n]+fr[n-1])/2; k=max(g*.25,40) if n<15 else g*.27; inlay(m-k,m+k,hh*.17,hh*.83,hh*.10,.34)
        for n in(17,19):
            m=(fr[n]+fr[n-1])/2; inlay(m-16,m+16,hh*.17,hh*.83,0,.30)
        m=(fr[21]+fr[20])/2; g=(fr[21]-fr[20])*.30; lab=Image.new('RGB',(int(hh*.68),int(2*g)),(224,226,224)); e=ImageDraw.Draw(lab); e.text((lab.width/2,lab.height/2),'PAUL STANLEY',font=ImageFont.truetype('C:/Windows/Fonts/arialbd.ttf',int(hh*.088)),fill=(20,20,22),anchor='mm'); lab=lab.transpose(Image.TRANSPOSE); im.paste(lab,(int(m-lab.width/2),int(hh/2-lab.height/2)))
        e=hh*.045; d.rectangle((0,0,w,e),fill=(238,234,220)); d.rectangle((0,hh-e,w,hh),fill=(238,234,220)); d.rectangle((w-14,0,w,hh),fill=(238,234,220))
    part(BOARD,board); part(BACK,lambda d,w,hh,im:[d.line((0,y,w,y),fill=tuple(int(9+34*np.exp(-((y/hh-.4)/.07)**2)) for _ in range(3))) for y in range(hh)])
    def pickup(d,w,hh,im):
        if studs: im.paste(Image.fromarray((np.clip(.80+.10*np.sin(np.mgrid[0:hh,0:w][0]/70+np.mgrid[0:hh,0:w][1]/110),0,1)[...,None]*np.array([226,228,233])).astype('u1'))); d.rectangle((0,0,w,hh),outline=(150,151,156),width=6)
        else: d.rectangle((0,0,w,hh),fill=(20,20,22)); d.rectangle((0,0,w,hh),outline=(56,56,60),width=7)
        d.rounded_rectangle((.14*w,.09*hh,.92*w-.06*w,.91*hh),40,fill=(9,9,10),outline=(44,44,47),width=6); tx=lambda i:w*(.5+(i/5-.5)*.56)
        for x in(.055,.945): d.ellipse((x*w-12,hh/2-12,x*w+12,hh/2+12),fill=(74,74,78))
        for a in(.31,.71):
            d.rounded_rectangle((.17*w,(a-.16)*hh,.83*w,(a+.16)*hh),36,fill=(24,24,27))
            for i in range(6): d.ellipse((tx(i)-19,a*hh-19,tx(i)+19,a*hh+19),fill=(196,196,200)); d.ellipse((tx(i)-9,a*hh-13,tx(i)+5,a*hh+1),fill=(240,240,242))
    part(PU,pickup)
    def bridge(d,w,hh,im):
        [d.line((0,y,w,y),fill=tuple(int(v) for v in np.array([210,212,216])*(.70+.32*np.sin(y/hh*np.pi)))) for y in range(hh)]; d.rectangle((0,0,w,hh),outline=(120,120,126),width=6); d.rectangle((.19*w,.14*hh,.81*w,.86*hh),fill=(52,52,56))
        for i in range(6): x=w*(.5+(i/5-.5)*.53); d.rounded_rectangle((x-33,.18*hh,x+33,.82*hh),8,fill=(206,207,211),outline=(30,30,32),width=4); d.line((x,.2*hh,x,.8*hh),fill=(70,70,74),width=8); d.ellipse((x-10,.62*hh,x+10,.62*hh+20),fill=(96,96,100))
        for x in(.09,.91): d.ellipse((x*w-52,hh/2-52,x*w+52,hh/2+52),fill=(232,232,235),outline=(90,90,95),width=7); d.line((x*w-28,hh/2+18,x*w+28,hh/2-18),fill=(50,50,54),width=12)
    part(BR,bridge)
    def tail(d,w,hh,im):
        [d.line((0,y,w,y),fill=tuple(int(v) for v in np.array([212,214,218])*(.66+.36*np.sin(y/hh*np.pi)))) for y in range(hh)]
        for i in range(6): x=w*(.5+(i/5-.5)*.53); d.line((x,0,x-10,hh*.75),fill=(34,34,38),width=16)
        for x in(.075,.925): d.ellipse((x*w-44,hh/2-44,x*w+44,hh/2+44),fill=(234,234,237),outline=(100,100,105),width=6); d.line((x*w-24,hh/2,x*w+24,hh/2),fill=(60,60,64),width=9)
    part(TP,tail)
    def knob(d,w,hh,im): d.rectangle((0,0,w,hh),fill=(14,14,16)); m=w/2; d.ellipse((6,6,w-6,hh-6),fill=(20,20,23),outline=(66,66,72),width=9); d.ellipse((m*.42,m*.42,w-m*.42,w-m*.42),fill=(12,12,14),outline=(48,48,53),width=6); d.arc((m*.2,m*.2,w-m*.2,w-m*.2),200,300,fill=(120,122,130),width=9)
    part(KN,knob); part(KS,lambda d,w,hh,im:[d.rectangle((0,0,w,hh),fill=(22,22,25))]+[d.line((x,0,x,hh),fill=(58,58,64),width=5) for x in range(0,w,20)])
    part(MET,lambda d,w,hh,im:[d.line((0,y,w,y),fill=tuple(int(v) for v in np.array([208,209,214])*(.72+.34*np.sin(y/hh*np.pi)))) for y in range(hh)]); part(DARK,lambda d,w,hh,im:(d.rectangle((0,0,w,hh),fill=(16,16,18)),d.rectangle((0,0,w,hh*.2),fill=(52,52,56))))
    part(PEARL,lambda d,w,hh,im:im.paste(Image.fromarray((np.clip(.86+.05*np.sin(np.mgrid[0:hh,0:w][0]/26+np.mgrid[0:hh,0:w][1]/60),0,1)[...,None]*np.array([246,247,250])).astype('u1')))); part(CREAM,lambda d,w,hh,im:d.rectangle((0,0,w,hh),fill=(240,236,222))); part(BLACK,lambda d,w,hh,im:d.rectangle((0,0,w,hh),fill=(10,10,12)))
    part(CHROME,lambda d,w,hh,im:d.rectangle((0,0,w,hh),fill=(178,180,185))); part(SW,lambda d,w,hh,im:(d.rectangle((0,0,w,hh),fill=(190,190,194)),d.ellipse((8,8,w-8,hh-8),fill=(238,232,214) if studs else (214,214,218),outline=(150,146,130) if studs else (70,70,74),width=9),d.ellipse((w*.28,hh*.28,w*.72,hh*.72),fill=(18,18,20))))
    im=Image.fromarray((np.clip(t,0,1)*255).astype('u1')).resize((size,size),Image.LANCZOS); return np.asarray(im).astype('f4')/255
if __name__=='__main__': m=model(); print(m.count,'triangles',len(m.f),'points',len(m.v),'box',m.v['p'].min(0).round(1),m.v['p'].max(0).round(1),'uv',m.v['uv'].min(0),m.v['uv'].max(0))
