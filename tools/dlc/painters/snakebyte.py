"""James Hetfield's ESP Snakebyte: a mahogany body of his own drawing, two active EMGs under metal, a snake at the twelfth fret.
Built from nothing, traced from ESP's own photo of a black one. python snakebyte.py counts it"""
import dean,shapes; from shapes import *; import logos; from scipy.ndimage import distance_transform_edt,gaussian_filter
G=.4809; r_=lambda P:[(428+(y-607.5)*G,268+(2020-x)*G) for x,y in P]; h_=lambda P:r_([(2010+x/4,490+y/4) for x,y in P]); s_=lambda P:r_([(1290+x/6,500+y/6) for x,y in P]) # the photo's dots, its headstock's four times as large, its inlay's six
NUT,SADDLE=268,923.; HERE_=os.path.dirname(os.path.abspath(__file__))
def rect(x0,y0,x1,y1): (a,d),(c_,b)=r_([(x0,y0),(x1,y1)]); return a,b,c_,d
BODY=r_([(1112,546),(1100,538),(1088,524),(1078,503),(1036,408),(1031,401),(1022,400),(960,405),(870,418),(820,424),(780,424),(745,417),(715,407),(670,382),(595,338),(465,264),(350,196),(180,98),(78,42),(62,35),(54,37),(49,45),(43,79),(36,160),(33,227),(35,290),(40,370),(50,440),(58,474),(62,482),(102,516),(132,545),(170,595),(188,622),(208,660),(220,690),(234,734),(247,785),(264,833),(276,862),(286,887),(332,946),(367,981),(386,992),(404,992),(488,950),(532,931),(634,894),(728,869),(773,861),(808,858),(832,861),(878,874),(1000,917),(1143,978),(1262,1038),(1275,1037),(1284,1027),(1261,932),(1254,918),(1232,911),(1212,892),(1107,780),(1097,764),(1089,742),(1087,715),(1095,695),(1112,678)])
HEAD=h_([(40,290),(88,285),(140,250),(190,190),(230,110),(255,72),(300,62),(350,78),(1425,940),(1443,970),(1435,1000),(1400,1020),(1040,1145),(1000,1150),(985,1130),(990,1060),(975,1010),(930,975),(800,890),(600,795),(400,725),(250,685),(90,647),(40,645)])
POSTS=h_([(380,258),(528,378),(674,490),(820,608),(965,725),(1110,835)]); PEGS=h_([(440,105),(588,225),(725,335),(872,450),(1018,570),(1160,688)]); END=r_([(1033,0)])[0][1]
ARCH=h_([(88,365),(200,368),(300,378),(370,405),(415,440),(435,470),(410,505),(360,540),(280,560),(180,572),(88,573)]); SIGN=[h_(P) for P in([(170,380),(188,383),(192,410),(183,440),(165,455)],[(120,488),(160,472),(205,480),(207,505)],[(170,455),(275,462)],[(180,485),(313,487)],[(243,432),(220,405),(240,470),(256,550),(270,518)])]
TAIL,BRIDGE,PB,PN=rect(548,500,583,718),rect(640,513,675,706),rect(713,509,808,706),rect(937,509,1032,706); STUDS=r_([(564,517),(564,699)]); POSTS2=r_([(655,526),(656,692)])
KNOBS=r_([(512,781),(382,853)]); SWITCH=r_([(600,832)])[0]
k_=lambda P:r_([(2403-2*x,607.5+(y-453)*2) for x,y in P]); CAVITY=k_([(876,572),(880,585),(1035,600),(1049,590),(1049,575),(945,508),(930,507),(880,560)]); BATTERY=k_([(972,508),(982,472),(990,469),(1052,469),(1057,475),(1047,513),(1040,518),(976,518)])
FR,BK,HF,HB=fit(BODY,FRONT),fit(BODY,REAR),fit(HEAD,FACE1),fit(HEAD,FACE2); HTOP=lambda y:.40+min(0,(y-262))*S*.20
DK,PR=(404,232,428,256),(403,260,429,286)
lo=(h_([(550,632)])[0]); U=np.array(h_([(550+392,632+166)])[0])-lo; U/=np.hypot(*U); V=np.array([U[1],-U[0]])*-1; V=V if V[0]>0 else -V; g_=.25*G
at_=lambda P,z=1.:[tuple(np.array(lo)+U*u*g_*z+V*v*g_*z) for u,v in P]
ESP=[(at_(P),v) for P,v in(([(0,0),(104,0),(98,22),(38,22),(34,36),(88,36),(82,54),(28,54),(24,68),(272,72),(266,92),(-8,92)],255),([(132,0),(236,0),(230,20),(172,20),(168,28),(240,28),(252,40),(244,72),(236,80),(120,80),(126,60),(196,60),(198,50),(130,50),(118,38),(122,8)],255),([(262,0),(366,0),(380,14),(370,56),(354,70),(296,70),(290,92),(258,92),(274,48),(330,48),(336,24),(256,24)],255))]
LTD=[(at_(P),v) for P,v in(([(0,0),(34,0),(22,66),(116,66),(110,92),(-16,92)],255),([(104,0),(244,0),(238,26),(188,26),(176,92),(142,92),(154,26),(98,26)],255),([(262,0),(362,0),(380,18),(368,76),(348,92),(246,92)],255),([(290,26),(342,26),(334,66),(282,66)],0))]
m_=np.array(at_([(184,46)])[0]); NAME=logos.Patch(m_,U,410*g_,112*g_,(360,372,512,398))
FINISH={'black':('Black Satin','All the light goes in. None of it comes out.','black','ESP'),'white':('Snow White','Cold, clean and sharp at every corner.','white','ESP'),
 'camo':('Kuiu Camo','Good luck hiding anything this loud.','camo','ESP'),'purple':('See-Thru Purple Sunburst','Five hundred made, all of them tuned low.','purple','LTD')}
def wide(f): # its tail wing is wider than the others' paper: a wider sheet while it is painted
    def g(*a,**k):
        was=(dean.OX,dean.CW); dean.OX=shapes.OX=140; dean.CW=shapes.CW=520
        try: return f(*a,**k)
        finally: dean.OX=shapes.OX=was[0]; dean.CW=shapes.CW=was[1]
    return g
def pickup(M,B,pic):
    x0,y0,x1,y1=B; box(M,x0,y0,x1,y1,-.02,.15,pic,taper=.02,side=DK); w,h=x1-x0,y1-y0; u=lambda a,b:(pic[0]+a*(pic[2]-pic[0]),pic[1]+b*(pic[3]-pic[1])); a,b=.118,.072
    box(M,x0+w*a,y0+h*b,x1-w*a,y1-h*b,.13,.40,(*u(a,b),*u(1-a,1-b)),taper=.05,side=MET)
def model(what='black'):
    M=Mesh(); C={}; mark=lambda n:C.__setitem__(n,len(M.f)-sum(C.values()))
    slab(M,BODY,lambda y:0,lambda y:-1.62,FR,BK,.10,[(0,SIDE)]); mark('body'); slab(M,HEAD,HTOP,lambda y:HTOP(y)-.5,HF,HB,.05,[(0,EXTRA)]); mark('headstock'); neck(M,21.3,29.6,NUT,END,DK); mark('neck')
    box(M,428-21.3,NUT-5,428+21.3,NUT+1,.3,.70,CREAM,taper=.03); NAME.lay(M,NAME.corners(),lambda y:HTOP(y)+.03); mark('nut and name')
    for p,b in zip(POSTS,PEGS): tuner(M,p,b,HTOP(p[1]),PR,.95)
    mark('tuners'); pickup(M,PN,(PU[2],PU[3],PU[0],PU[1])); pickup(M,PB,PU); mark('pickups')
    x0,y0,x1,y1=BRIDGE; box(M,x0+10,y0+1,x1-10,y1-1,.22,.60,BR,taper=.05,side=DK); [drum(M,x,y,.34,-.02,.50,8,SW,DK,.95) for x,y in POSTS2]
    x0,y0,x1,y1=TAIL; box(M,x0+4,y0+1,x1-4,y1-1,.16,.56,TP,taper=.10,side=DK); [drum(M,x,y,.36,-.02,.60,8,SW,DK,.95) for x,y in STUDS]; mark('bridge and tailpiece')
    for x,y in KNOBS: drum(M,x,y,.39,-.02,.62,12,KN,KS,.93)
    drum(M,*SWITCH,.33,-.02,.12,10,SW,DK,.9); x,y=SWITCH; tube(M,[(X(x),.1,Z(y)),(X(x+2),.60,Z(y+5))],[.08,.13],DK,5); mark('knobs and switch')
    (x,y),=r_([(188,606)]); tube(M,[(X(x),-.8,Z(y+d)) for d in(-4,6,7,10)],[.10,.10,.23,.23],DK,6); x,y=r_([(1085,612)])[0]; drum(M,x,y+8,.2,-1.95,-1.6,6,DK,DK,1); (x,y),=r_([(283,884)]); tube(M,[(X(x-3),-.8,Z(y-3)),(X(x+2),-.8,Z(y+2))],.36,DK,6); mark('strap buttons and socket'); return done(M,C)
def strings():
    L=[]
    for i in range(6):
        a=(i/5-.5)*2; w=.045-.005*i; n=(X(428+a*17.5),.76,Z(NUT)); b=(X(428+a*26.6),.78,Z(SADDLE)); t=(X(428+a*26.6),.42,Z(TAIL[1]+3)); x,y=POSTS[i]; L+=[(n,b,w),(b,t,w),(n,(X(x),HTOP(y)+.32,Z(y)),w)]
    return L
def quilt(seed=4): # pillows of figured maple across the grain: light where the wood swells
    gx,gy=grid(); H,W=gx.shape; r=np.random.default_rng(seed); n=lambda s,a:(lambda v:v/v.std()*a)(gaussian_filter(r.normal(0,1,(H//3,W//3)),s)); up=lambda m:np.asarray(Image.fromarray(m.astype('f4')).resize((W,H),Image.BICUBIC))
    a=n((2.6,8),1.); b=n((4.5,13),1.); fold=np.clip(.48+.26*a+.16*b,0,1); crease=np.exp(-(n((3.2,9),1.)/.16)**2)*np.clip(n((7,7),1.)+.4,0,1); return up(np.clip(fold-.55*crease,0,1)),up(n((1,4),1.)),up(n((26,.7),1.))
@wide
def paint(what='black',size=512):
    _,_,kind,name=FINISH[what]; gx,gy=grid(); H,W=gx.shape; one=np.ones((H,W,3),'f4'); n1=rough(1,(9,.6),(24,.4)); ink=one*c(17,17,19); u=gx*.5+gy*.4
    edge=lambda P,w:np.clip(1-distance_transform_edt(poly(P,.1)>.5)/K/w,0,1)
    # the arm's side is cut away in a long flat; the light falls on it otherwise
    flat=poly(r_([(20,470),(62,478),(130,452),(220,428),(320,412),(450,405),(600,402),(705,404),(660,300),(300,100),(20,-30)]),.8); flat2=poly(r_([(880,416),(960,436),(1030,470),(1080,512),(1120,420),(1000,380),(880,400)]),.8); fl=np.clip(flat+flat2,0,1)
    if kind=='black': coat=one*c(25,26,30)*(1+.10*n1)[...,None]; coat=coat+(.055*fl*(np.clip((1100-gy)/500,.3,1)))[...,None]+.025*edge(BODY,10)[...,None]; back=one*c(23,24,27); trim=(22,23,26); hd=one*c(26,27,31)+.03*edge(HEAD,5)[...,None]; hback=one*c(20,21,24)
    if kind=='white': coat=one*c(240,241,241)*(1-.045*(1-fl)-.06*edge(BODY,7))[...,None]; back=one*c(230,231,231)*(1-.05*edge(BODY,7))[...,None]; trim=(226,227,227); hd=one*c(238,239,239)*(1-.06*edge(HEAD,4))[...,None]; hback=one*c(228,229,229)
    if kind=='camo':
        im=Image.open(HERE_+'/art/snake_camo.png').convert('RGB'); w,h=im.size; big=np.zeros((H,W,3),'f4')+c(166,160,160); A=np.asarray(im.resize((w*3*K//3*1,h*K),Image.LANCZOS)).astype('f4')/255; x0,y0=(148-shapes.OX)*K,(90-OY)*K; big[y0:y0+A.shape[0],x0:x0+A.shape[1]]=A[:H-y0,:W-x0]
        coat=big*(.97+.05*fl-.10*edge(BODY,6))[...,None]; back=big; trim=(118,110,104); hd=big*(1-.08*edge(HEAD,4))[...,None]; hback=one*c(24,25,28)
    if kind=='purple':
        fold,fine,grain=quilt(); k=np.clip(.10+1.05*fold+.05*fine+.05*grain,0,1); wood=mix(one*c(30,8,92),one*c(98,40,210),np.clip(k,0,1)); wood=mix(wood,one*c(54,34,190),np.clip(.5+.5*rough(3,(7,1.)),0,1)*.35)
        bu=lambda P,w:np.clip(edge(P,w)*1.25,0,1)**1.7; coat=mix(wood,one*c(9,7,15),bu(BODY,40)); coat=coat+(.05*fl)[...,None]*c(200,190,255); hd=mix(wood,one*c(9,7,15),bu(HEAD,13)); back=one*c(14,14,16); trim=(11,10,14); hback=one*c(14,14,16)
    f=coat.copy(); b=back.copy()
    sh=layer(lambda q,p:[q.rectangle(p([(x0-1,y0),(x1+2.5,y1+3.5)]),fill=255) for x0,y0,x1,y1 in(PN,PB)]+[q.rounded_rectangle(p([(x0+2,y0+2),(x1+3,y1+5)]),20,fill=255) for x0,y0,x1,y1 in(TAIL,BRIDGE)]+[q.ellipse(p([(x-8,y-7),(x+12,y+12)]),fill=255) for x,y in KNOBS],1.8); f=mix(f,f*.30,sh*.8); f=mix(f,c(14,14,15),dots([SWITCH],8.6)*.8)
    def lid(b,P,col,screws): b=mix(b,b*.45,poly(rng(P,-1.3),.4)); b=mix(b,one*c(*col),poly(P,.2)); b=mix(b,one*c(60,60,64),np.clip(poly(P,.2)-poly(rng(P,1),.2),0,1)*.7); return mix(mix(b,c(160,160,164),dots(screws,2.2)),c(40,40,44),dots(screws,.8))
    b=lid(b,CAVITY,(15,15,17),k_([(881,572),(935,511),(1042,589)])); b=lid(b,BATTERY,(124,125,128),k_([(976,508),(1051,478)])); inner=k_([(984,476),(1046,476),(1046,512),(984,512)]); b=mix(b,c(206,207,210),np.clip(poly(inner,.2)-poly(rng(inner,1.2),.2),0,1)); b=mix(b,one*c(60,60,64),layer(lambda q,p:q.line(p(r_([(1040,545),(1040,672)])),fill=255,width=3),.2)*.5)
    h=hd.copy(); dark=one*(c(15,15,17) if kind!='black' else c(25,26,30)); h=mix(h,dark,poly(ARCH,.2)); white=c(228,228,224); ar=layer(lambda q,p:q.line(p(ARCH),fill=255,width=2,joint='curve'),.12)
    if kind in('black','purple'): h=mix(h,white,ar)
    h=mix(h,white,layer(lambda q,p:[q.line(p(P),fill=255,width=2,joint='curve') for P in SIGN],.1)); h=mix(h,c(5,5,6),dots(POSTS,8.6,.5)); h=mix(h,c(52,52,57),np.clip(dots(POSTS,8.0)-dots(POSTS,6.8),0,1))
    hb=hback.copy(); hb=mix(hb,c(50,50,55),layer(lambda q,p:[q.rounded_rectangle(p([(x-8,y-7),(x+8,y+7)]),10,fill=255) for x,y in POSTS],.3)); hb=mix(hb,c(20,20,23),layer(lambda q,p:[q.rounded_rectangle(p([(x-7,y-6),(x+7,y+6)]),9,fill=255) for x,y in POSTS],.3))
    s=Sheet(); s.put(f,FR,FRONT); s.put(b,BK,REAR); s.put(h,HF,FACE1); s.put(hb,HB,FACE2)
    ground={'black':(26,27,31),'white':(236,237,237),'camo':(224,213,197),'purple':(34,12,84)}[kind]; NAME.paint(s,ground,lambda shapes_,pen,z:shapes_(ESP if name=='ESP' else LTD,(18,18,20) if kind in('white','camo') else (232,232,226)))
    def inlay(q,fr,w,h2,im):
        at=lambda P:[((y-NUT)/(END-NUT)*w,(.5+(x-428)/(2*(21.3+8.3*(y-NUT)/(END-NUT))))*h2) for x,y in s_(P)]; col=(236,238,244)
        for n in(3,5,7,9,15,17,19,21): x=(fr[n]+fr[n-1])/2; q.ellipse((x-22,h2/2-22,x+22,h2/2+22),fill=(226,228,232))
        q.polygon(at([(500,500),(497,560),(505,620),(518,680),(527,740),(526,790),(515,835),(470,880),(400,900),(340,893),(340,920),(410,935),(490,925),(560,890),(612,845),(614,760),(613,700),(612,580),(595,530),(588,490),(600,455),(615,440),(650,430),(690,450),(715,470),(722,500),(735,522),(765,525),(778,512),(750,498),(748,470),(760,450),(790,445),(808,460),(812,482),(822,465),(850,452),(825,430),(805,400),(780,388),(700,376),(640,376),(590,385),(545,410),(505,450),(480,490),(450,545),(425,600),(408,660),(418,668),(435,615),(465,555)]),fill=col)
        for w_,P in((19,[(385,610),(330,608),(280,625),(245,660),(225,715),(228,780),(250,830),(290,880),(340,905),(390,915)]),(14,[(385,610),(425,630),(443,680),(435,730),(410,765),(370,780),(330,780),(300,755),(290,738)]),(12,[(190,908),(230,922),(265,905),(300,860),(350,790),(380,740),(412,660)]),(10,[(520,805),(440,820),(370,815),(330,800)]),(10,[(640,810),(665,825),(680,855),(662,882)])): q.line(at(P),fill=col,width=int(w_*1.75),joint='curve')
        for n in(11,12,13): q.line((fr[n],0,fr[n],h2),fill=(176,174,164),width=9)
        q.ellipse([v for p in at([(762,420),(778,405)]) for v in p][:2]+[at([(762,420)])[0][0]+14,at([(762,420)])[0][1]+14],fill=(20,20,22))
    s.part(BOARD,board(SADDLE-NUT-13,END-NUT,22,inlay,wood=(40,35,35) if kind!='purple' else (52,42,38),edge=None,wire=(206,204,192))); s.round(trim if kind not in('camo','purple') else (18,18,20),40 if kind!='white' else 12)
    cov=(128,126,122) if kind=='camo' else (62,61,64)
    def emg(q,w,h2,im):
        q.rectangle((0,0,w,h2),fill=(17,17,19)); q.rectangle((0,0,w,h2),outline=(50,50,54),width=8); [(q.ellipse((x*w-15,y*h2-15,x*w+15,y*h2+15),fill=(70,70,74)),q.line((x*w-8,y*h2,x*w+8,y*h2),fill=(12,12,13),width=5)) for x in(.05,.95) for y in(.12,.5,.88)]
        a,b_,c2,d=.118*w,.072*h2,.882*w,.928*h2; r=np.random.default_rng(2); q.rounded_rectangle((a,b_,c2,d),26,fill=cov)
        for y in range(int(b_)+6,int(d)-6): v=.86+.22*np.sin((y-b_)/(d-b_)*np.pi)+r.normal(0,.03); q.line((a+7,y,c2-7,y),fill=tuple(int(min(255,z*v)) for z in cov))
        q.rounded_rectangle((a,b_,c2,d),26,outline=tuple(min(255,int(v*2.5)) for v in cov),width=7)
        for i in range(6): x=w*(.5+(i/5-.5)*.575); y=.735*h2; q.ellipse((x-24,y-24,x+24,y+24),fill=(178,178,176),outline=(30,30,32),width=5)
        for x,y in((0,0),(0,1),(0,2)): q.line((c2-40-52+x,d-78+y*9,c2-40-28+x,d-78+y*9),fill=(214,214,212),width=4)
        q.line((c2-88,d-60,c2-88,d-80),fill=(214,214,212),width=4); q.line([(c2-60,d-60),(c2-60,d-79),(c2-52,d-66),(c2-44,d-79),(c2-44,d-60)],fill=(214,214,212),width=4); q.arc((c2-38,d-80,c2-18,d-60),40,330,fill=(214,214,212),width=4)
    s.part(PU,emg)
    def tom(q,w,h2,im):
        q.rectangle((0,0,w,h2),fill=(21,21,23)); q.rectangle((0,0,w,12),fill=(66,66,70))
        for i in range(6): x=w*(.5+(i/5-.5)*.70); q.polygon([(x-44,30),(x+44,30),(x+44,h2-24),(x-44,h2-24)],fill=(48,48,52)); q.rectangle((x-44,h2*.42,x+44,h2*.52),fill=(104,104,108)); q.rectangle((x-9,20,x+9,h2-20),fill=(8,8,9)); q.ellipse((x-18,h2-44,x+18,h2-10),fill=(84,84,88))
    s.part(BR,tom); s.part(TP,lambda q,w,h2,im:[q.line((0,y,w,y),fill=(int(20+70*np.exp(-((y/h2-.35)/.12)**2)),)*3) for y in range(h2)])
    s.part(KN,lambda q,w,h2,im:[q.rectangle((0,0,w,h2),fill=(20,20,23)),q.ellipse((10,10,w-10,h2-10),fill=(33,33,37),outline=(62,62,68),width=9),q.arc((40,40,w-40,h2-40),190,285,fill=(100,100,108),width=10)]); s.part(KS,lambda q,w,h2,im:[q.rectangle((0,0,w,h2),fill=(24,24,27))]+[q.line((x,0,x,h2),fill=(56,56,62),width=5) for x in range(0,w,26)])
    s.metal(MET,tuple(int(v*.9) for v in cov)); s.flat(DK,(19,19,21)); s.metal(PR,(40,40,44)); s.part(SW,lambda q,w,h2,im:[q.rectangle((0,0,w,h2),fill=(24,24,26)),q.ellipse((8,8,w-8,h2-8),fill=(44,44,48),outline=(88,88,92),width=7),q.line((.15*w,.5*h2,.85*w,.5*h2),fill=(9,9,10),width=20)]); s.flat(SIDE,trim); s.flat(EXTRA,trim if kind!='camo' else (150,142,136)); s.flat(CREAM,(234,230,216)); s.flat(BLACK,(14,14,16)); return s.out(size)
if __name__=='__main__': m=model(); print(m.count,'triangles',len(m.f),'uv',m.v['uv'].min(0),m.v['uv'].max(0))
