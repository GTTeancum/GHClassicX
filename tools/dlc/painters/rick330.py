"""The 1966 Rickenbacker 330/12: twelve strings, a cat's-eye hole, two toaster pickups, the R for a tailpiece, six keys behind the headstock's slots.
Built from nothing, traced from photos of one made that November. python rick330.py counts it"""
from shapes import *; import logos; from scipy.ndimage import distance_transform_edt,gaussian_filter
NUT,END,SADDLE=268,743,922; r_=lambda P:[(428+(x-434)*.5339,SADDLE+(y-880)*.5339) for x,y in P]; h_=lambda P:[(428+(x-445.5)*.2638,NUT+(y-803)*.2638) for x,y in P] # as measured on the photos: body, headstock
BODY=r_([(485,543),(515,540),(545,533),(580,518),(620,491),(655,459),(685,428),(700,415),(712,413),(724,423),(733,445),(737,475),(734,510),(724,550),(708,590),(695,622),(689,648),(690,668),(700,692),(720,725),(745,765),(768,812),(784,860),(794,905),(798,955),(795,1000),(784,1045),(766,1090),(740,1130),(705,1165),(660,1193),(610,1213),(555,1227),(500,1234),(435,1236),(375,1233),(320,1224),(265,1207),(215,1183),(170,1151),(130,1110),(98,1060),(76,1010),(64,958),(63,915),(70,870),(85,825),(105,785),(130,747),(155,712),(174,683),(183,660),(184,638),(177,605),(162,565),(148,525),(141,485),(145,445),(158,405),(180,365),(205,335),(224,320),(235,320),(245,335),(262,370),(285,412),(315,455),(345,490),(372,512),(384,522)])
HEAD=h_([(366,803),(366,760),(357,715),(340,675),(318,640),(302,605),(299,560),(300,450),(301,300),(303,120),(330,104),(370,84),(420,64),(470,50),(520,39),(548,37),(558,42),(562,55),(568,110),(575,220),(585,340),(597,480),(599,530),(590,575),(568,620),(545,660),(530,700),(525,740),(525,803)])
PLATE=h_([(374,789),(378,730),(386,640),(395,560),(402,480),(410,410),(425,340),(445,280),(470,228),(487,206),(489,300),(497,450),(508,600),(520,720),(526,789)]); SLOTS=[h_([(369,185),(374,170),(385,166),(396,172),(401,190),(402,330),(400,450),(394,540),(380,560),(374,500),(371,350)]),h_([(488,125),(494,111),(505,107),(516,113),(520,130),(521,300),(526,450),(527,590),(515,610),(503,560),(494,420),(488,270)])]
FACEP=h_([(338,550),(353,418),(355,285),(541,223),(545,363),(556,493)]); FACEB=h_([(245,538),(258,415),(262,292),(620,213),(634,358),(638,484)]); BEHIND=[*zip(h_([(385,500),(385,362),(385,228)]),h_([(286,480),(290,355),(285,218)])),*zip(h_([(504,160),(505,303),(510,440)]),h_([(590,140),(597,290),(608,415)]))]
HOLE=r_([(283,681),(289,695),(290,720),(296,737),(280,760),(250,800),(220,850),(195,900),(175,945),(165,958),(153,956),(153,945),(160,905),(180,850),(205,800),(235,745),(260,705),(275,686)])
GUARD=r_([(487,612),(526,612),(528,592),(540,592),(580,615),(640,668),(690,728),(725,785),(748,850),(757,905),(757,945),(745,990),(722,1040),(690,1085),(655,1118),(641,1124),(625,1112),(590,1075),(560,1025),(540,970),(528,910),(522,855),(522,782),(487,780)]); UPPER=r_([(487,612),(526,612),(528,592),(540,592),(580,615),(640,668),(690,728),(725,785),(729,796),(708,796),(650,802),(600,815),(560,838),(531,868),(523,868),(522,782),(487,780)])
SCREWS=r_([(549,619),(664,741),(547,855),(643,1100)]); KNOBS=r_([(601,905),(686,900),(606,987),(688,989)]); BLEND,SWITCH=r_([(648,1030),(646,832)])
q_=lambda x0,y0,x1,y1:(*r_([(x0,y0)])[0],*r_([(x1,y1)])[0]); PICKUPS=[q_(347,543,525,616),q_(343,780,522,852)]; BRIDGE=q_(350,872,518,909)
BAR=r_([(361,1100),(375,1085),(410,1060),(440,1047),(480,1043),(500,1045),(506,1055),(501,1085),(480,1087),(440,1091),(405,1106),(380,1133),(371,1133)]); TAIL=r_([(366,1118),(380,1128),(405,1103),(440,1088),(500,1080),(490,1140),(466,1240),(396,1240),(386,1190)])
HTOP=lambda y:.42+min(0,(y-258))*S*.17; FR,BK,HF,HB=fit(BODY,FRONT),fit(BODY,REAR),fit(HEAD,FACE1),fit(HEAD,FACE2)
FINISH={'fire':('Fireglo','Red at the edges, honey in the middle. Jangle included.'),'maple':('Mapleglo','Bare maple under clear gloss. Eight miles high.'),'jet':('Jetglo','Black and white, like the first television appearance.'),'azure':('Azureglo','California sky, twelve strings wide.'),'burgundy':('Burgundyglo','Deep red with a grain that shows in the lights.')}
def model(what='fire'):
    M=Mesh(); C={}; mark=lambda n:C.__setitem__(n,len(M.f)-sum(C.values()))
    slab(M,BODY,lambda y:0,lambda y:-1.6,FR,BK,.07,[(0,SIDE)]); mark('body'); slab(M,HEAD,HTOP,lambda y:HTOP(y)-.55,HF,HB,.05,[(0,SIDE)]); mark('headstock'); neck(M,21.5,27.2,NUT,END,SIDE); mark('neck')
    box(M,428-21.5,NUT-4,428+21.5,NUT+1.5,.3,.68,BLACK,taper=.03); plate(M,PLATE,HTOP,lambda y:HTOP(y)+.05,HF,CREAM); logos.sheet_(M,h_([(444.4,518.7)])[0],(0,-1),115.2,lambda x,y:HTOP(y)+.065,logos.AT_RICK,rng(PLATE,.7)); mark('nut and name'); [tuner(M,p,b,HTOP(p[1]),PEARL,.80) for p,b in zip(FACEP,FACEB)]; mark('six keys')
    for (x,y),(bx,by) in BEHIND: # turned to the back: a housing on the side, its button behind
        s=-1 if x<428 else 1; h=HTOP(y); box(M,min(bx,bx-s*5),by-8,max(bx,bx-s*5),by+8,h-.50,h-.02,MET,taper=.03); tube(M,[(X(bx),h-.45,Z(by)),(X(bx)+.004,h-.80,Z(by))],.07,MET,3); box(M,bx-4,by-7,bx+4,by+7,h-1.15,h-.78,MET,taper=-.03)
    mark('six more'); plate(M,GUARD,-.02,.06,FR,CREAM); plate(M,UPPER,.05,.15,FR,CREAM); mark('guard')
    for x0,y0,x1,y1 in PICKUPS: box(M,x0,y0,x1,y1,-.02,.18,EXTRA,taper=.03,side=MET); w,g=(x1-x0)*.415,(y1-y0)*.34; mx,my=(x0+x1)/2,(y0+y1)/2; box(M,mx-w,my-g,mx+w,my+g,.15,.46,PU,taper=.08,side=MET)
    mark('pickups'); x0,y0,x1,y1=BRIDGE; box(M,x0,y0,x1,y1,-.02,.40,BR,taper=.03,side=MET); box(M,x0+8,y0+1.5,x1-8,y1-6,.36,.64,TP,taper=.05,side=MET); mark('bridge')
    plate(M,TAIL,.06,.14,FR); plate(M,BAR,.10,.34,FR); (x,y),=r_([(432,1212)]); box(M,x-12,y-5,x+12,y+5,.12,.30,MET,taper=.06); mark('the R')
    for x,y in KNOBS: drum(M,x,y,.55,.04,.48,12,KN,KS,.80)
    drum(M,*BLEND,.40,.04,.38,10,KN,KS,.80); drum(M,*SWITCH,.26,.1,.24,8,MET,MET,.9); tube(M,[(X(SWITCH[0]),.2,Z(SWITCH[1])),(X(SWITCH[0]+2),.66,Z(SWITCH[1]-3))],[.08,.13],BLACK,5); mark('knobs')
    for (x,y),d in zip(r_([(230,321),(432,1236)]),(-1,1)): tube(M,[(X(x),-.8,Z(y)),(X(x),-.8,Z(y+d*4)),(X(x),-.8,Z(y+d*5)),(X(x),-.8,Z(y+d*8))],[.10,.10,.24,.24],MET,6)
    mark('strap buttons'); return done(M,C)
def strings(): # twelve, in pairs; each to its own key
    L=[]; P=[]; [P.extend((FACEP[i],BEHIND[i][0])) for i in range(6)]
    for i in range(12):
        a=(i//2/5-.5)*2; o=(-1.75,1.75)[i%2]; w=.04; e=.012*(i%2); nx,bx=428+a*16.6+o*.85,428+a*23.5+o; n=(X(nx),.74+e,Z(NUT)); b=(X(bx),.76+e,Z(SADDLE-6)); t=(X(428+a*22+o+1),.36+e,Z(r_([(0,1088-a*18)])[0][1])); x,y=P[i]; L+=[(n,(X(x),HTOP(y)+(.30 if i%2==0 else .06),Z(y)),w)]
        if i%2: m=lambda p,q:tuple((np.array(p)+q)/2); L+=[(m(n,n0),m(b,b0),w,2),(m(b,b0),m(t,t0),w,2)]
        n0,b0,t0=n,b,t
    return L
def paint(what='fire',size=512):
    gx,gy=grid(); H,W=gx.shape; one=np.ones((H,W,3),'f4'); n1,n2=rough(1,(9,.6),(24,.4)),rough(2,(40,.5),(120,.5)); u=gx*.55+gy*.35; sheen=np.exp(-((u-590+12*n1)/20)**2)[...,None]; d=distance_transform_edt(poly(BODY,.1)>.5)/K; d=gaussian_filter(np.minimum(d,110),14)
    def maple(sd): q=rough(sd,(5,.7),(14,.3)); ring=np.sin(gx/5.5+3.2*q+gy*.012)*.5+.5; return one*c(230,170,100)*(1+.025*n2+.02*n1)[...,None]*(1-.035*(ring**4)*(.6+.4*n1))[...,None]
    def coat(w,t): # the finish over the wood; t: 0 by the edge, 1 within
        if what=='jet': return one*c(13,13,15)
        if what=='maple': return w*c(255,250,238)*1.02
        if what=='azure': return one*c(14,92,172)*(1+.05*n1+.03*n2)[...,None]*(.90+.10*t)[...,None]
        if what=='burgundy': return w/w.mean((0,1))*c(124,22,22)*(.86+.14*t)[...,None]
        a,b,e=c(255,240,216),c(212,62,28),c(142,14,16); m=np.clip(t*2.6,0,1); g=np.clip((t-.30)/.70,0,1); s_=lambda q:q*q*(3-2*q); inner=w*a; mid_=w/c(230,170,100)*b; out=w/c(230,170,100)*e; return mix(mix(out,mid_,s_(m)),inner,s_(g))
    gl=.10 if what=='jet' else .05; t=np.clip((d-12)/76,0,1); f=coat(maple(5),t)+sheen*gl; b=coat(maple(8),np.clip((d-12)/76,0,1))+sheen*gl
    b=mix(b,b*.86,np.clip(1-np.abs(gx-428)/.5,0,1)*.5*(what in('fire','maple','burgundy'))); (hx,hy),=r_([(420,526)]); heel=layer(lambda q,p:q.rounded_rectangle(p([(428-25,hy-14),(428+25,hy+15)]),40,fill=255),.4); hc={'fire':(112,10,14),'maple':(196,138,84),'jet':(11,11,13),'azure':(10,70,140),'burgundy':(92,14,16)}[what]; b=mix(b,c(*hc)*.6,np.clip(heel-layer(lambda q,p:q.rounded_rectangle(p([(428-24,hy-13),(428+24,hy+14)]),40,fill=255),.4),0,1)); b=mix(b,c(*hc),heel*.55)
    # the hole: dark within, the wood of its floor just showing
    inside=one*c(104,74,48)*(1.1+.4*np.clip((gy-870)/60,-1,1))[...,None]; deep=layer(lambda q,p:q.polygon(p([(x-3,y-2) for x,y in HOLE]),fill=255),1.6); f=mix(f,c(20,12,9),poly(rng(HOLE,-.7),.2)); f=mix(f,mix(one*c(16,10,8),inside,deep),poly(HOLE,.2))
    under=layer(lambda q,p:[q.polygon(p([(x+1.4,y+2.2) for x,y in P]),fill=255) for P in(GUARD,BAR,TAIL)]+[q.rectangle(p([(a-1,e),(g+3,i+4)]),fill=255) for a,e,g,i in(*PICKUPS,BRIDGE)],1.8); R_=poly(TAIL,.2); f=mix(f,f*.35,under*.8*(1-.55*R_))
    white=one*c(243,243,240); G=poly(GUARD,.2); f=mix(f,white*.97,G); up=poly(UPPER,.2); f=mix(f,c(120,120,120),np.clip(layer(lambda q,p:q.polygon(p([(x+1,y+2.4) for x,y in UPPER]),fill=255),1.2)*G-up,0,1)*.55); f=mix(f,white,up); f=mix(f,c(70,70,72),dots(KNOBS,14.6,1.2)*.5); f=mix(f,c(70,70,72),dots([BLEND],10.8,1.2)*.5)
    f=mix(f,c(120,120,124),dots(SCREWS,3.1)); f=mix(f,c(214,214,218),dots(SCREWS,2.4)); f=mix(f,c(80,80,84),dots(SCREWS,.8))
    # the tailpiece: an R in chrome, the body's colour through it
    chrome=one*(np.clip(.60+.34*np.sin((gx*.6+gy)/6.5),0,1)[...,None]*c(222,224,230)); L=lambda P,w:layer(lambda q,p:(q.line(p(r_(P)),fill=255,width=int(w*K),joint='curve'),[q.ellipse(p([(x-w/2,y-w/2),(x+w/2,y+w/2)]),fill=255) for x,y in r_(P)]),.25)
    A=np.linspace(-1.9,1.75,12); bowl=[(405,1137)]+[(410+20*np.cos(t),1157+23*np.sin(t)) for t in A]+[(404,1180)]; bars=np.max([L([(371,1124),(384,1180),(398,1238)],4.2),L([(499,1084),(486,1150),(464,1238)],4.2),L([(398,1238),(464,1238)],5.5),L([(393,1200),(470,1200)],3),L([(395,1138),(406,1200)],5.6),L(bowl,4.8),L([(414,1176),(438,1186),(452,1202)],5.6),L([(434,1180),(446,1160),(456,1130),(468,1110),(484,1108)],5)],0)*R_; ring=np.clip(bars-gaussian_filter(bars,2.2)*.55,0,1); f=mix(f,c(18,16,16),np.clip(gaussian_filter(bars,3)*1.3,0,1)*R_*.55); f=mix(f,chrome*(.72+.5*ring)[...,None],bars); B=poly(BAR,.2); f=mix(f,one*np.clip(.18+.72*np.exp(-((gx*.45+gy-1186)/7)**2)+.45*np.exp(-((gx*.45+gy-1222)/5)**2),0,1)[...,None]*c(226,228,234),B); f=mix(f,c(206,208,214),np.clip(B-poly(rng(BAR,1.3),.2),0,1))
    # headstock: five planks across, two slots, the white plate with the name running up it
    w=maple(12); plank=np.zeros((H,W)); [plank.__iadd__(v*np.clip((gx-a)*3,0,1)*np.clip((e-gx)*3,0,1)) for a,e,v in((380,399,.10),(399,420,0),(420,437,.42),(437,460,0),(460,480,.10))]; hy0,hy1=h_([(0,60)])[0][1],h_([(0,760)])[0][1]; mid_=(hy0+hy1)/2-6; hb0=coat(w,np.clip(.56-((gy-mid_)/72)**2,0,.5) if what=='fire' else np.ones((H,W))); h=hb0*(1-(plank if what in('fire','maple','burgundy') else plank*.0))[...,None]+sheen*gl*.6; hb=h.copy()
    for P in SLOTS: h=mix(h,c(150,96,56) if what!='jet' else c(60,60,62),poly(rng(P,-.8),.2)); h=mix(h,c(22,9,8),poly(P,.25))
    pins=h_([(385,228),(385,362),(385,500),(504,160),(505,303),(510,440)]); h=mix(h,c(176,176,180),layer(lambda q,p:[q.rectangle(p([(x-3.6,y-1.5),(x+3.6,y+1.5)]),fill=255) for x,y in pins],.2)); h=mix(h,h*.4,np.clip(layer(lambda q,p:q.polygon(p([(x+.8,y+1.2) for x,y in PLATE]),fill=255),.9),0,1)*.6); h=mix(h,white,poly(PLATE,.15))
    h=mix(h,c(130,130,134),dots(h_([(473,268),(389,766),(505,767)]),1.9)); h=mix(h,h*.35,dots([(x+.8,y+1.2) for x,y in FACEP],6.4,1)*.8)
    for P,(bw,bh) in((FACEB,(9,14)),): hb=mix(hb,c(186,187,192),layer(lambda q,p:[q.rounded_rectangle(p([(x-7,y-11),(x+7,y+11)]),12,fill=255) for x,y in FACEP],.2)); hb=mix(hb,c(120,121,126),layer(lambda q,p:[q.line(p([(x+o,y-6),(x+o,y+6)]),fill=255,width=2) for x,y in FACEP for o in(-4,-2,0,2,4)],.1))
    s=Sheet(); logos.rick(s); s.put(f,FR,FRONT); s.put(b,BK,REAR); s.put(h,HF,FACE1); s.put(hb,HB,FACE2)
    def inlay(q,fr,w_,h2,im):
        for n in(3,5,7,9,12,15,17,19): [q.ellipse(((fr[n]+fr[n-1])/2-g,h2*y-g,(fr[n]+fr[n-1])/2+g,h2*y+g),fill=(246,232,186)) for g in(19 if n<15 else 16,) for y in((.27,.73) if n==12 else (.5,))]
    s.part(BOARD,board(SADDLE-NUT-4,END-NUT,21,inlay,wood=(168,92,38),edge=None,wire=(206,206,198)))
    nk={'fire':(168,30,18),'maple':(214,158,96),'jet':(14,14,16),'azure':(14,88,166),'burgundy':(112,20,20)}[what]; s.round(nk,50); q=s.Q; y0,y1=BACK[1]*q,BACK[3]*q; k0,k1=int(y0+(y1-y0)*.42),int(y0+(y1-y0)*.60)
    if what in('fire','maple','burgundy'): s.t[k0:k1,BACK[0]*q:BACK[2]*q]*=np.array((.80,.62,.5) if what=='maple' else (.86,1.7,.8) if what=='fire' else (.75,.7,.7)) # the walnut down its middle
    def rim(q,w_,h2,im): im.paste(Image.fromarray((np.clip(.70+.22*np.sin(np.mgrid[0:h2,0:w_][0]/h2*6.3+.4),0,1)[...,None]*np.array((214,216,222))).astype('u1'))); q.rectangle((0,0,w_,h2),outline=(96,96,102),width=8); [q.ellipse((x*w_-13,y*h2-13,x*w_+13,y*h2+13),fill=(120,116,100)) for x in(.035,.965) for y in(.18,.5,.82)]
    s.part(EXTRA,rim)
    def toaster(q,w_,h2,im): # chrome with two black slots
        im.paste(Image.fromarray((np.clip(.76+.22*np.sin(np.mgrid[0:h2,0:w_][0]/h2*7+1),0,1)[...,None]*np.array((216,218,224))).astype('u1'))); q.rectangle((0,0,w_,h2),outline=(84,84,90),width=10); [(q.rounded_rectangle((.06*w_,a*h2,.94*w_,(a+.27)*h2),46,fill=(17,17,19),outline=(74,74,80),width=8)) for a in(.15,.58)]
    s.part(PU,toaster)
    def base(q,w_,h2,im): im.paste(Image.fromarray((np.clip(.52+.40*np.sin(np.mgrid[0:h2,0:w_][0]/h2*5),0,1)[...,None]*np.array((216,218,224))).astype('u1'))); [q.ellipse((x*w_-22,y*h2-22,x*w_+22,y*h2+22),fill=(90,90,96)) for x in(.05,.95) for y in(.25,.75)]
    s.part(BR,base)
    def saddles(q,w_,h2,im): q.rectangle((0,0,w_,h2),fill=(40,40,43)); [(q.rectangle((x-34,.10*h2,x+34,.90*h2),fill=(206,207,212),outline=(30,30,33),width=6),q.line((x-13,.10*h2,x-13,.90*h2),fill=(70,70,76),width=6),q.line((x+13,.10*h2,x+13,.90*h2),fill=(70,70,76),width=6)) for i in range(6) for x in(w_*(.5+(i/5-.5)*.72),)]
    s.part(TP,saddles)
    def knob(q,w_,h2,im): q.rectangle((0,0,w_,h2),fill=(12,12,14)); m=w_/2; q.ellipse((6,6,w_-6,h2-6),fill=(20,20,23),outline=(48,48,53),width=7); yy,xx=np.mgrid[0:h2,0:w_]; g=np.hypot(xx-m,yy-m)<.56*m; a=np.asarray(im).copy(); t_=np.arctan2(yy-m,xx-m); a[g]=(np.clip(.70+.24*np.cos(2*t_+1.2),0,1)[...,None]*np.array((226,227,232)))[g].astype('u1'); im.paste(Image.fromarray(a)); q.line((m,m*.10,m,m*.38),fill=(236,236,236),width=11)
    s.part(KN,knob); s.part(KS,lambda q,w_,h2,im:[q.rectangle((0,0,w_,h2),fill=(20,20,23))]+[q.line((x,0,x,h2),fill=(52,52,57),width=5) for x in range(0,w_,20)]); s.metal(MET); s.flat(DARK,(18,18,20)); s.flat(CREAM,(240,240,236)); s.flat(BLACK,(14,14,16)); s.metal(PEARL,(196,195,192))
    s.flat(SIDE,{'fire':(150,24,18),'maple':(220,166,102),'jet':(12,12,14),'azure':(12,80,152),'burgundy':(104,18,18)}[what]); return s.out(size)
if __name__=='__main__': m=model(); print(m.count,'triangles',len(m.f),'uv',m.v['uv'].min(0),m.v['uv'].max(0))
