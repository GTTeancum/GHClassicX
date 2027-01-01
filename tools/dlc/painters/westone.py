"""The Electra-Westone X189 of 1984, a Phoenix from Matsumoku: two humbuckers with a single coil between, three knobs, a two-post Bendmaster tremolo, everything on it black.
Built from nothing, traced from photos of a red X189 and a graphite X185. python westone.py counts it"""
from shapes import *; import logos; from scipy.ndimage import distance_transform_edt,gaussian_filter
NUT,SADDLE=268,922; r_=lambda P:[(428+(x-532.5)*.617,SADDLE+(y-510.7)*.617) for x,y in P]; h_=lambda P:[(428+(x-345.5)*.252,NUT+(y-728)*.252) for x,y in P] # as measured on the photo: body, headstock
def b_(P): # the back's photo, the neck to its left, leaning a little
    return r_([(534+(y-425)*(.658 if y<425 else .885),32+(x-15)*.7325) for x,y in P])
BODY=r_([(389,34),(387,46),(386,60),(386,81),(391,100),(398,114),(406,123),(416,131),(425,136),(435,139),(444,140),(453,140),(464,136),(477,127),(484,116),(490,104),(579,104),(581,150),(581,198),(586,205),(596,212),(609,217),(625,219),(640,216),(653,211),(663,203),(676,188),(682,176),(685,160),(689,153),(698,155),(711,164),(721,174),(732,190),(739,210),(740,224),(739,237),(734,255),(723,281),(712,307),(707,322),(704,341),(704,360),(706,374),(711,391),(730,433),(750,477),(767,520),(776,552),(780,579),(780,607),(774,635),(766,654),(757,670),(744,685),(730,697),(710,708),(682,718),(660,724),(635,728),(588,732),(555,733),(495,732),(450,729),(417,725),(387,717),(367,710),(349,702),(332,691),(319,681),(306,668),(292,650),(279,624),(273,605),(269,581),(269,560),(275,531),(283,511),(293,492),(320,450),(345,410),(356,389),(367,359),(373,326),(373,303),(367,274),(355,232),(342,199),(330,168),(323,143),(321,125),(321,107),(324,87),(329,75),(337,61),(352,46),(367,37),(380,33)])
HEAD=h_([(264,728),(264,702),(255,677),(235,652),(212,635),(210,625),(235,545),(262,460),(300,345),(335,240),(362,150),(376,95),(380,58),(384,46),(396,41),(412,43),(432,51),(454,70),(471,95),(483,120),(498,144),(520,165),(512,187),(498,217),(491,245),(488,275),(490,305),(498,345),(510,385),(519,420),(522,460),(520,500),(514,540),(504,582),(480,609),(456,634),(440,660),(431,690),(427,728)])
POSTS=h_([(270,582),(299,492),(326,405),(352,316),(380,232),(408,143)]); ROD=h_([(281,718),(284,680),(300,648),(345,607),(388,648),(409,682),(411,718)]); RODSCREWS=h_([(348,620),(299,708),(394,708)]); TREE=h_([(402,428)])[0]
box_=lambda x0,y0,x1,y1:(*r_([(x0,y0)])[0],*r_([(x1,y1)])[0]); NECKP,MIDP,BRIDGEP=box_(462,230,603,301),box_(459,325,604,378),box_(461,400,603,470); END=r_([(0,228)])[0][1]
TREM=r_([(458,494),(461,487),(468,485),(598,485),(604,488),(605,496),(604,532),(594,558),(588,561),(470,560),(464,552),(459,532)]); PIVOTS=r_([(468,492),(587,492)]); SOCKET=r_([(584,530)])[0]
KNOBS=r_([(635,479),(674,539),(714,600)]); JACK=r_([(646,675)])[0]; SWITCH=r_([(388,164)])[0]
CAVITY=r_([(481,331),(590,331),(590,533),(481,533)]); COVER=b_([(566,540),(574,526),(590,522),(740,528),(878,537),(898,548),(905,566),(896,590),(850,626),(785,668),(757,674),(730,664),(620,607),(574,582),(565,562)]); LID=r_([(367,123),(398,168)]); PLATE=r_([(499,109),(569,109),(569,208),(499,208)])
FR,BK,HF,HB=fit(BODY,FRONT),fit(BODY,REAR),fit(HEAD,FACE1),fit(HEAD,FACE2); HTOP=lambda y:.42+min(0,(y-254))*S*.18
DK,PR,KT=(404,232,428,256),(403,260,429,286),(464,292,494,322) # black, the black buttons, a knob's top: out of the way of the name
NAME=logos.Patch((453.7,181.9),(0,-1),101,23,(360,372,512,424))
# name, about, the middle, the edge, how metallic
FINISH={'pearl':('Pearl Burst','Started out white. Forty years of smoke and sunlight had other ideas.',(236,235,212),(234,224,160),.15),
 'red':('Lipstick Red','One coat, one color, no apologies.',(212,22,26),(206,18,24),0),
 'redburst':('Red Burst','Pink in the middle, trouble at the edges.',(228,134,122),(186,12,24),.5),
 'black':('Jet Black','Black guitar, black neck, black everything.',(13,13,15),(13,13,15),0),
 'blueburst':('Blue Burst','Deep water with the lights on.',(70,150,166),(6,50,112),.6),
 'graphite':('Graphite','Pencil lead and pearl dust, straight from 1984.',(58,57,51),(46,46,43),1.),
 'silverstone':('Silverstone','Called silver in the catalog. It is bronze.',(92,66,54),(74,52,44),1.),
 'rose':('Rose Metallic','Dark red until the spotlight finds it.',(102,22,32),(80,14,24),.8)}
def pickup(M,B,pic,rows): # a black frame and its coils standing in it, all from one picture
    x0,y0,x1,y1=B; box(M,x0,y0,x1,y1,-.02,.17,pic,taper=.03,side=DK); at=lambda q:(pic[0]+(q[0]-x0)/(x1-x0)*(pic[2]-pic[0]),pic[1]+(q[1]-y0)/(y1-y0)*(pic[3]-pic[1])); h=(y1-y0)
    for r in rows:
        P=pill((x0+x1)/2,y0+h*r[0],(x1-x0)*.735,h*r[1],5); t=ears(P); _,o=inset(P,.1); I=inset(P,.8)[0]; a=[M.v((X(q[0]),.44,Z(q[1])),(0,1,0),at(q)) for q in I]; [M.tri(*(a[i] for i in q)) for q in t]
        R=[[M.v((X(q[0]),y,Z(q[1])),(-o[k][0],n,-o[k][1]),mid(DK)) for k,q in enumerate(L)] for L,y,n in((I,.44,1),(P,.38,.2),(P,.15,0))]; [M.quad(p[k],p[(k+1)%len(P)],q[(k+1)%len(P)],q[k]) for p,q in zip(R,R[1:]) for k in range(len(P))]
def model(what='pearl'):
    M=Mesh(); C={}; mark=lambda n:C.__setitem__(n,len(M.f)-sum(C.values()))
    slab(M,BODY,lambda y:0,lambda y:-1.62,FR,BK,.13,[(0,SIDE)]); mark('body'); slab(M,HEAD,HTOP,lambda y:HTOP(y)-.5,HF,HB,.05,[(0,DK)]); mark('headstock'); neck(M,20.6,27.2,NUT,END,DK); mark('neck')
    box(M,428-20.6,NUT-4,428+20.6,NUT+1.5,.3,.70,DK,taper=.03); plate(M,ROD,HTOP,lambda y:HTOP(y)+.04,HF,DK); x,y=TREE; box(M,x-10,y-2,x+10,y+2,HTOP(y),lambda y:HTOP(y)+.30,DK,taper=.03); NAME.lay(M,NAME.within(rng(HEAD,1)),lambda y:HTOP(y)+.03); mark('nut, rod cover and name')
    for x,y in POSTS: tuner(M,(x,y),(x-18.6,y-3),HTOP(y),PR,.76)
    mark('tuners'); two=((.30,.36),(.70,.36)); pickup(M,NECKP,PU,two); pickup(M,MIDP,BR,((.5,.47),)); pickup(M,BRIDGEP,PU,two); mark('pickups')
    plate(M,TREM,-.02,.17,FR,DK); [drum(M,x,y,.27,.1,.36,8,KT,DK,.9) for x,y in PIVOTS]
    for i in range(6): x=428+(i/5-.5)*51-1; box(M,x-4.3,SADDLE-7,x+4.3,SADDLE+26,.15,lambda y:.62-.0125*(y-SADDLE+7),TP,taper=.035,side=DK)
    (x,y)=SOCKET; drum(M,x,y,.24,.15,.42,7,KT,DK,.9); A=[(x,y,.35),(x+2,y-3,.86),(x+17,y-48,1.02),(x+37,y-86,1.02),(x+50,y-147,.92)]; BARS and tube(M,[(X(a),h,Z(b)) for a,b,h in A],[.085]*4+[.075],MET,5); mark('tremolo')
    for x,y in KNOBS: drum(M,x,y,.56,-.02,.12,14,KN,KS,.98); drum(M,x,y,.52,.12,.56,14,KT,KS,.80)
    mark('knobs'); drum(M,*SWITCH,.30,-.02,.10,10,SW,MET,.9); tube(M,[(X(SWITCH[0]),.05,Z(SWITCH[1])),(X(SWITCH[0]-2),.62,Z(SWITCH[1]-6))],[.08,.13],DK,5); drum(M,*JACK,.29,-.02,.06,8,SW,MET,.92)
    for (x,y),(dx,dy) in zip(r_([(362,38),(527,732)]),((-.55,-.84),(0,1))): tube(M,[(X(x+dx*d),-.8,Z(y+dy*d)) for d in(0,6,7,10)],[.10,.10,.23,.23],MET,6)
    mark('switch, socket and strap buttons'); return done(M,C)
def strings():
    L=[]
    for i in range(6):
        a=(i/5-.5)*2; w=.045-.005*i; n=(X(428+a*17),.76,Z(NUT)); b=(X(427+a*25.5),.76,Z(SADDLE-4)); t=(X(427+a*25.5),.62,Z(SADDLE+7)); x,y=POSTS[i]; L+=[(n,b,w),(b,t,w),(n,(X(x),HTOP(y)+.32,Z(y)),w)]
    return L
def paint(what='pearl',size=512):
    _,_,mid_,edge,flake=FINISH[what]; gx,gy=grid(); H,W=gx.shape; one=np.ones((H,W,3),'f4'); n1,n2=rough(1,(9,.6),(24,.4)),rough(2,(40,.5),(120,.5)); u=gx*.55+gy*.35; sheen=(np.exp(-((u-585+5*n1)/34)**2))[...,None]; r=np.random.default_rng(6)
    dust=gaussian_filter(r.normal(0,1,(H,W)),.8)*2.2; d=gaussian_filter(np.minimum(distance_transform_edt(poly(BODY,.1)>.5)/K,110),10); t=np.clip((d-4)/80,0,1); t=t*t*(3-2*t)
    coat=mix(one*c(*edge),one*c(*mid_),t)*(1+flake*(.035*dust+.045*n1))[...,None]+sheen*(.10 if what=='black' else .06+.05*flake)
    if what=='pearl': coat=coat*(1+.010*n1+.006*n2)[...,None]*mix(one,c(255,250,234),np.clip(.5+.4*n1,0,1)*.4) # it did not yellow evenly
    f=coat.copy(); b=coat.copy(); ink=one*c(17,17,19)
    # the front: what stands on it throws a little shade
    sh=layer(lambda q,p:[q.rectangle(p([(x0-1,y0),(x1+2.5,y1+3.5)]),fill=255) for x0,y0,x1,y1 in(NECKP,MIDP,BRIDGEP)]+[q.polygon(p([(x+1.5,y+3) for x,y in TREM]),fill=255)]+[q.ellipse(p([(x-13,y-12),(x+16,y+17)]),fill=255) for x,y in KNOBS],1.8); f=mix(f,f*.30,sh*.85)
    Tm=poly(TREM,.2); f=mix(f,ink*1.3+sheen*0,Tm); f=mix(f,c(66,66,71),np.clip(Tm-poly(rng(TREM,1.1),.2),0,1)*.8); y0=SADDLE-8; f=mix(f,c(4,4,5),layer(lambda q,p:q.rounded_rectangle(p([(428-31,y0),(428+30,y0+37)]),8,fill=255),.4)); f=mix(f,c(58,58,63),dots([(428+(i/5-.5)*51-1+s,SADDLE-10) for i in range(6) for s in(-2.4,2.4)],1.5)); f=mix(f,c(4,4,5),dots([SOCKET],6.4)); f=mix(f,c(70,70,75),np.clip(dots([SOCKET],7.6)-dots([SOCKET],6.4),0,1)*Tm)
    f=mix(f,c(30,28,26),dots([JACK],8.4)); f=mix(f,c(30,28,26)*1.0,dots([SWITCH],8.6)*.7)
    # the back: the springs' cover, the electrics', the switch's, and the neck's plate
    def lid(b,P,screws): b=mix(b,b*.45,poly(rng(P,-1.3),.4)); b=mix(b,ink,poly(P,.2)); b=mix(b,c(44,44,48),np.clip(poly(P,.2)-poly(rng(P,1),.2),0,1)*.7); b=mix(b,c(168,168,172),dots(screws,2.2)); return mix(b,c(50,50,54),dots(screws,.8))
    (x0,y0_),(x1,y1_)=CAVITY[0],CAVITY[2]; b=lid(b,CAVITY,[(x,y) for x in(x0+4,x1-4) for y in(y0_+4,(y0_+y1_)/2,y1_-4)]); b=lid(b,COVER,b_([(664,533),(798,541),(828,624),(686,630)])); (p0,p1)=LID; wide=lambda g:layer(lambda q,p:(q.line(p([p0,p1]),fill=255,width=int(2*g*K)),[q.ellipse(p([(x-g,y-g),(x+g,y+g)]),fill=255) for x,y in LID]),.25); b=mix(b,b*.45,wide(10.6)); b=mix(b,ink,wide(9.4)); b=mix(b,c(168,168,172),dots([p0,p1],2))
    b=lid(b,PLATE,[(x+a,y+e) for (x,y),(a,e) in zip(PLATE,((5,5),(-5,5),(-5,-5),(5,-5)))])
    h=ink*1.02+sheen*.02; h=mix(h,c(52,53,58),np.clip(poly(HEAD,.2)-poly(rng(HEAD,1.1),.2),0,1)*.7); h=mix(h,c(7,7,8),layer(lambda q,p:q.polygon(p([(x+.6,y-1) for x,y in ROD]),fill=255),.8)*.9); h=mix(h,ink*1.35,poly(ROD,.2)); h=mix(h,c(150,150,154),dots(RODSCREWS,1.8)); h=mix(h,c(40,40,44),dots(RODSCREWS,.7)); h=mix(h,c(5,5,6),dots(POSTS,8.2,.8)); h=mix(h,c(58,58,63),np.clip(dots(POSTS,7.4)-dots(POSTS,6.3),0,1)); h=mix(h,c(130,130,134),dots([(TREE[0],TREE[1]+8)],1.6))
    hb=ink*1.0; hb=mix(hb,c(64,64,69),layer(lambda q,p:[q.rounded_rectangle(p([(x-9,y-7),(x+7,y+7)]),10,fill=255) for x,y in POSTS],.3)); hb=mix(hb,c(26,26,29),layer(lambda q,p:[q.rounded_rectangle(p([(x-8,y-6),(x+6,y+6)]),9,fill=255) for x,y in POSTS],.3)); hb=mix(hb,c(120,120,124),dots([(x-6,y) for x,y in POSTS],1.4))
    s=Sheet(); s.put(f,FR,FRONT); s.put(b,BK,REAR); s.put(h,HF,FACE1); s.put(hb,HB,FACE2); NAME.paint(s,(17,17,19),lambda shapes,pen,z:shapes(logos.WESTONE,(222,30,38)))
    def inlay(q,fr,w,h2,im): [q.ellipse(((fr[n]+fr[n-1])/2-12,h2*y-14,(fr[n]+fr[n-1])/2+12,h2*y+14),fill=(232,230,222)) for n in(3,5,7,9,12,15,17,19,21) for y in((.3,.7) if n==12 else (.5,))]
    s.part(BOARD,board(SADDLE-NUT,END-NUT,22,inlay,wood=(46,30,27),edge=None,wire=(202,202,196))); s.round((15,15,17),40)
    def frame(q,w,h2,rows,screws):
        q.rectangle((0,0,w,h2),fill=(27,27,30)); q.rectangle((0,0,w,h2),outline=(58,58,63),width=9)
        [(q.ellipse((x*w-17,y*h2-17,x*w+17,y*h2+17),fill=(112,110,106),outline=(12,12,13),width=5),q.line((x*w-9,y*h2-9,x*w+9,y*h2+9),fill=(30,30,32),width=5)) for x,y in screws]
        if len(rows)>1: q.rounded_rectangle((.115*w,.09*h2,.885*w,.91*h2),16,fill=(5,5,6))
        for y,t in rows:
            q.rounded_rectangle((.1325*w,(y-t/2)*h2,.8675*w,(y+t/2)*h2),int(t*h2/2),fill=(19,19,21),outline=(50,50,55),width=6)
            for i in range(6): x=w*(.5+(i/5-.5)*.585); q.ellipse((x-24,y*h2-24,x+24,y*h2+24),fill=(152,151,146),outline=(8,8,9),width=6); q.ellipse((x-9,y*h2-9,x+9,y*h2+9),fill=(24,24,26))
    four=[(x,y) for x in(.045,.955) for y in(.13,.87)]; s.part(PU,lambda q,w,h2,im:frame(q,w,h2,((.30,.36),(.70,.36)),four+[(.055,.5),(.945,.5)])); s.part(BR,lambda q,w,h2,im:frame(q,w,h2,((.5,.47),),[(x,y) for x in(.045,.955) for y in(.17,.83)]+[(.105,.5),(.895,.5)]))
    def saddle(q,w,h2,im): # the block, its two screws, the slot the string goes down, a spring behind
        q.rectangle((0,0,w,h2),fill=(8,8,9)); q.rectangle((.02*w,0,.98*w,.48*h2),fill=(44,44,49)); q.rectangle((.02*w,0,.98*w,.07*h2),fill=(96,96,102)); [q.ellipse((x*w-90,.10*h2,x*w+90,.24*h2),fill=(12,12,13)) for x in(.2,.8)]; q.rectangle((.40*w,.05*h2,.60*w,.44*h2),fill=(6,6,7))
        [q.rectangle((.30*w,y*h2,.70*w,(y+.030)*h2),fill=(122,116,104)) for y in np.arange(.52,.90,.062)]; q.rectangle((.25*w,.93*h2,.75*w,h2),fill=(70,70,75))
    s.part(TP,saddle)
    def knob(q,w,h2,im):
        m=w/2; q.rectangle((0,0,w,h2),fill=(13,13,15)); [q.line((m+.99*m*np.sin(a),m-.99*m*np.cos(a),m+.84*m*np.sin(a),m-.84*m*np.cos(a)),fill=(226,226,222),width=11 if k%2 else 17) for k,a in enumerate(np.linspace(-2.5,2.5,21))]; q.ellipse((.30*m,.30*m,1.70*m,1.70*m),fill=(20,20,22),outline=(58,58,64),width=8); q.arc((.42*m,.42*m,1.58*m,1.58*m),195,300,fill=(92,92,100),width=9)
    s.part(KT,lambda q,w,h2,im:[q.rectangle((0,0,w,h2),fill=(15,15,17)),q.ellipse((5,5,w-5,h2-5),fill=(23,23,26),outline=(60,60,66),width=8),q.ellipse((.2*w,.2*h2,.8*w,.8*h2),outline=(38,38,43),width=5),q.arc((.12*w,.12*h2,.88*w,.88*h2),190,290,fill=(98,98,106),width=9)]); s.part(KN,knob); s.part(KS,lambda q,w,h2,im:[q.rectangle((0,0,w,h2),fill=(20,20,22))]+[q.line((x,0,x,h2),fill=(56,56,61),width=6) for x in range(0,w,20)])
    s.metal(MET,(74,74,80)); s.flat(DK,(20,20,22)); s.metal(PR,(46,46,51)); s.part(SW,lambda q,w,h2,im:[q.rectangle((0,0,w,h2),fill=(66,65,64)),q.ellipse((8,8,w-8,h2-8),fill=(150,147,140)),q.ellipse((.27*w,.27*h2,.73*w,.73*h2),fill=(8,8,9))]); s.flat(SIDE,tuple(int(v) for v in edge))
    return s.out(size)
if __name__=='__main__': m=model(); print(m.count,'triangles',len(m.f),'uv',m.v['uv'].min(0),m.v['uv'].max(0))
