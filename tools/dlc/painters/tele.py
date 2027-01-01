"""The Telecaster, with its own two pickups or a pair of humbuckers, and Brad Paisley's: the two Road Worn sparkles, the black sparkle Esquire, and the Lost Paisley of 1967. Traced from photos over the Strats' plan, and made of the same parts.
python tele.py counts them"""
import strat; from strat import *
BODY=xy('343.7,657.7 355.7,663.3 373.7,670.7 389.3,679.7 395,679.3 400,682 401,694 455,694 457,717.7 461.7,725.3 468.7,730.7 474.7,732.7 482.7,732.7 490.3,730.7 499,726.3 505.7,720.3 510.7,713.7 517,701 524.7,676.7 530,670.7 538.3,667 545.3,668 553.3,672.7 560,681.3 565.7,698.7 565.7,727.3 560.3,750.3 547.7,781.3 543.3,795 541.7,806.7 543,828.7 548,844 574.7,900 584.3,927.7 590.7,960 590.7,980.7 586.7,1001 579.3,1020.7 565,1040.3 546.3,1055.7 533,1061.7 511.3,1067 489,1070 430,1071.7 391,1070.7 360,1068 333,1063 312,1055 297,1045 288,1035.7 273.3,1010.7 268,989.3 267,967 268.3,949.7 274.3,924.3 297.7,867 308,847.3 314.7,822.7 314,798.7 301,763.3 292.3,738.7 289,717.3 291,694.3 295,682.7 302.3,672.7 317,662.3 327,660')
HEADT=xy('448.4,269 447.6,254.3 447.6,243.6 449.7,230.2 453.8,216.8 459.9,200.7 465,187.3 467.2,176.6 466.6,166 463.9,155.2 460.5,144.5 459.7,137.8 461.3,131 465.8,124.4 469.8,117.7 471.7,111 471.2,103 467.2,95.7 460.5,91 451,89.3 443,91.4 437.7,96.8 433.7,105.6 421.6,147 405.5,198 394.8,232.9 393,241 394.3,246.8 398.8,251.6 404.2,256.4 406.3,262 406.3,269')
POSTST=xy('407.7,228.3 414.6,205.3 422.1,182 429.4,158.4 436.9,135 443.8,112.3')
GUARDT=xy('401,694.6 392,696 381.5,702 371,713.5 361.6,730 354.3,750 348,773 344.9,796 343.8,819 345.3,842 348,859 351,864.5 358,866.5 544,866.5 549.5,864 550.5,857 545,838 540.5,822 538.6,808 541,794 547,777 554.5,756 560.8,733 562,712 559,694 553,680.5 545,673 537,672.5 530,677.5 524,689 519,706 511.5,721 501,732 490.5,738 478,739.6 469.6,737.5 462,731 457,723 455,712')
SCREWT=xy('392.5,704 464.5,744.3 541.5,684.5 545.5,753.6 354,777 354.5,857.8 488,857.5 542.5,857.5'); PLATE=xy('393,855 465,855 467,857 467,942 465,944.5 393,944.5 391,942 391,857'); CTRL=turned([(p-520.5,q-931) for p,q in pill(520.5,931,162,33,7)],(520.5,931),np.pi/2); LEAD=((428,879.7),.285); KNOBT=xy('521,926 521,990'); SWT=(521,885)
T_=dict(shape='tele',body=BODY,headp=HEADT,posts=POSTST,end=742,frets=21,w=(20.8,27.7),knobs=KNOBT,rev=False,lock=False,stick=False,top=.20,logo='strat',ink=(24,20,18),board='m',neck=(232,186,112),head=None,metal=(206,207,212),knob=(206,207,212),tip=BLK,pu='tele',wear=0.,art=None,kind='sparkle',wood='ash',guard=None,cover=BLK,label='TELECASTER',plate=(206,207,212),necked=True,bare=None,brass=(200,160,76))
LEFT_S=xy('270,905 283,912 293,946 307,978 312.5,1013 318,1041 334,1064 300,1080 240,1000'); LEFT_B=xy('270,885 287.5,891 284,915 296,946 303,988 305,1023 326,1052 332,1066 300,1080 240,1000'); SIDES=[xy('566,880 571,894 576,912 582,931 600,940 590,890'),xy('567,715 562.5,730 557.5,750 575,760 580,715')]
FINISH={
 'silver':('Silver Sparkle','Worn through to the wood right where his arm goes.',dict(T_,coat=(178,180,184),art_g='paisley_silver',bare=[LEFT_S]+SIDES)),
 'black':('Black Sparkle','Midnight, with the stars left on.',dict(T_,coat=(28,26,34),art_g='paisley_black',bare=[LEFT_B]+SIDES)),
 'esquire':('Black Sparkle Esquire','One pickup. He never needed the other one.',dict(T_,coat=(28,26,34),art_g='paisley_black',bare=[LEFT_B]+SIDES,necked=False,plate=(24,24,27),label='ESQUIRE')),
 'lost':('Lost Paisley','Blue flowers from 1967, found again.',dict(T_,coat=(16,104,176),art='lost_paisley',art_g=None,kind='plain',neck=(224,162,76),brass=(196,197,202))),
 'pink':('Old Pink','A 1968 that faded from red to famous.',dict(T_,coat=(170,58,88),art='pink_paisley',art_g=None,kind='plain',neck=(226,170,92),brass=(196,197,202),edge=(244,206,206)))}
W,BK_=(240,239,234),(20,20,22); R_=dict(T_,kind='plain',art_g=None,board='r',neck=(232,196,138),brass=(196,197,202),guard=W)
for k,n,d,z in( # the plain ones
 ('butter','Butterscotch Blonde','The one that started the argument.',dict(kind='wood',coat=(234,180,92),guard=BK_,board='m',neck=(228,182,110),brass=(200,160,76))),
 ('red','Candy Red','Bad for your teeth, good for the back row.',dict(kind='metal',coat=(172,16,30))),
 ('green','Seafoam Green','Calm water. Loud amplifier.',dict(coat=(142,200,170),guard=(244,240,226))),
 ('burst','Sunburst','A Texas evening, more or less.',dict(kind='burst',coat=(238,168,66),mid=(160,62,22),edge=(44,14,8))),
 ('ash','Natural Ash','A plank with a plan.',dict(kind='wood',coat=(218,172,108),guard=BK_,board='m'))): FINISH['std_'+k]=(n,d,dict(R_,**z))
H_=dict(R_,pu='hh',guard=BK_,metal=(34,34,37),plate=(24,24,27),knob=BK_,brass=(44,44,48),neck=(236,208,160))
for k,n,d,z in( # the pairs of humbuckers
 ('orange','Metallic Orange','Traffic cone by day, stage light by night.',dict(kind='metal',coat=(190,76,16))),
 ('butter','Butterscotch Blonde','Vintage paint, zero vintage manners.',dict(kind='wood',coat=(234,184,100))),
 ('red','Candy Apple Red','One bite and the amp turns itself up.',dict(kind='metal',coat=(164,14,26))),
 ('white','Arctic White','Cold front moving in from stage left.',dict(coat=(240,240,234))),
 ('blue','Lake Placid Blue','Placid is the lake. Not the guitar.',dict(kind='metal',coat=(34,92,152))),
 ('burst','3-Color Sunburst','Three colors, two humbuckers, one warning.',dict(kind='burst',coat=(244,182,68),mid=(206,56,22),edge=(18,12,11)))): FINISH['hh_'+k]=(n,d,dict(H_,**z))
def city(q,fr,w,h,im): # the board: a city from the second fret on, and the name; measured off a photo four dots to one, its nut at 38 and its scale 3848 long
    Z=3; I=Image.new('L',(2860*Z,320*Z)); d=ImageDraw.Draw(I); B=1430; top=lambda x:55-5*(x-38)/2800; low=lambda x:318+47*(x-38)/2800
    sky=[(470,76),(512,93),(514,104),(545,104),(547,150),(558,157),(576,157),(578,150),(616,150),(622,128),(655,128),(660,200),(702,202),(712,240),(718,260),(762,260),(770,235),(775,210),(780,153),(834,153),(838,303),(893,303),(893,266),(954,266),(958,215),(1008,215),(1010,236),(1069,236),(1074,188),(1090,194),(1115,194),(1122,186),(1126,144),(1167,138),(1230,122),(1278,122),(1278,112),(1310,112),(1310,124),(1350,124),(1355,142),(1380,142),(1405,132),(1425,105)]
    sky+=[(B+x,y) for x,y in((0,103),(40,103),(40,130),(72,130),(72,160),(115,160),(117,128),(143,128),(145,160),(212,160),(212,112),(868,115),(890,115),(892,107),(905,118),(935,122),(938,128),(972,128),(975,113),(1035,113),(1035,105),(1115,105),(1120,88),(1165,74),(1165,68))]; s=lambda L:[(x*Z,y*Z) for x,y in L]
    d.polygon(s(sky),fill=255); [d.line(s([(x,a),(x,b)]),fill=0,width=5*Z) for x,a,b in((546,88,152),(619,90,128),(700,168,203),(777,130,156),(955,118,215),(1071,120,190),(1124,88,146),(1231,88,122),(B+142,100,128),(B+1040,75,103),(B+1075,75,103))]
    ft=ImageFont.truetype('C:/Windows/Fonts/impact.ttf',300); t=Image.new('L',(2400,500)); ImageDraw.Draw(t).text((1200,250),'GODZILLA',font=ft,fill=255,anchor='mm'); t=t.crop(t.getbbox()).resize((646*Z,178*Z),Image.LANCZOS).rotate(180); pad=Image.new('L',I.size); pad.paste(t,((B+211)*Z,115*Z)); f=np.asarray(pad)>127
    from scipy.ndimage import binary_dilation,binary_fill_holes
    fat=binary_dilation(f,iterations=4*Z); a=np.asarray(I)>127; a=(a|binary_fill_holes(fat))&~f; a=Image.fromarray((a*255).astype('u1')); x=fr[1:]; L=3848.; W=int(round((38+L*(o_end-NUT)/(SADDLE-NUT))))
    out=np.asarray(a).astype('f4')/255; xs=np.linspace(38,W,w)*Z; X_=np.clip(xs.astype(int),0,out.shape[1]-1); v=np.linspace(0,1,h)[:,None]; u=xs[None]/Z; Y_=np.clip(((top(u)+v*(low(u)-top(u)))*Z).astype(int),0,out.shape[0]-1); m=Image.fromarray((out[Y_,X_[None].repeat(h,0)]*255).astype('u1')).filter(ImageFilter.GaussianBlur(1.5)) 
    if FLIP: m=m.transpose(Image.FLIP_TOP_BOTTOM)
    im.paste(Image.new('RGB',(w,h),(238,241,245)),(0,0),m.resize(im.size) if m.size!=im.size else m); [q.line((n,0,n,h),fill=(206,200,182),width=9) for n in x]
o_end,FLIP=746,True
FINISH['zilla']=('Black Paisley','Insure the city before you plug in.',dict(R_,pu='soap',guard=None,art='godzilla',coat=(18,18,19),end=746,frets=22,boardc=(30,29,31),fing=(30,29,31),board='r',inlay=city,neck=(224,188,136),head=(24,24,26),ink=(226,226,228),metal=(150,149,150),knob=(160,159,160),brass=(140,139,140),tip=BK_))
SOAP=((384,748,472.5,792.5),(384,857.5,472.5,903.5)); HARD=[(391,915.5),(466,915.5),(467,916.5),(467,959.5),(466,960.5),(391,960.5),(390,959.5),(390,916.5)]
PUPS=((387,749.5,468,789.5),(388,846,469,886)); SHORT=[(389,902),(467,902),(469,904),(469,946),(467,948),(389,948),(387,946),(387,904)] # the humbuckers, and the short bridge behind them
def setup(what):
    o=NS(**FINISH[what][2]); o.name=what; o.FR,o.BK,o.HF,o.HB=fit(BODY,FRONT),fit(BODY,REAR),fit(HEADT,FACE1),fit(HEADT,FACE2); o.script=logos.Patch((451.3,164),(.115,-1),90,16,(360,372,512,424)); return o
def model(what='silver'):
    o=setup(what); M=Mesh(); C={}; mark=lambda n:C.__setitem__(n,len(M.f)-sum(C.values())); g=o.FR; top=lambda y:o.top
    slab(M,BODY,lambda y:0,lambda y:-1.62,g,o.BK,.07,[(0,SIDE)]); mark('body'); slab(M,HEADT,top,lambda y:o.top-.50,o.HF,o.HB,.05,[(0,EDGE2)]); mark('headstock'); neck(M,*o.w,NUT,o.end,EDGE); mark('neck')
    box(M,428-o.w[0],NUT-5,428+o.w[0],NUT+1,.1,.68,NUTB,taper=.03); box(M,435.5,205,447.5,209,o.top,.5,MET,taper=.03); o.script.lay(M,o.script.within([tuple(p) for p in rng(HEADT,1)]),lambda y:o.top+.02); mark('nut and name')
    for x,y in POSTST: peg(M,(x,y),(x-19,y-10),o.top,.92)
    mark('tuners'); o.pu=='soap' or raised(M,GUARDT,-.02,.07,g); mark('guard')
    hh=o.pu!='tele'; soap=o.pu=='soap'; [emg(M,*B) for B in SOAP if soap]; [humbucker(M,*B) for B in PUPS if hh and not soap]
    if o.necked and not hh: P=pill(427.5,759.5,65,15,5); raised(M,P,.05,.30,g,.07,2.)
    raised(M,HARD if soap else SHORT if hh else PLATE,-.02,.12,g,.03); hh or raised(M,coil(*LEAD,77,21),.1,.34,g,.05,2.); mark('pickups')
    if hh: [box(M,x-4.6,914+12*soap,x+4.6,941+13*soap,.12,lambda y:.60-.011*(y-914-12*soap),TP,taper=.03,side=BRASS) for x in(428.5+(i/5-.5)*54 for i in range(6))]
    else:
     for x in(408.8,428.7,449.5): box(M,x-9.6,917,x+9.6,925,.14,.56,TP,taper=.05,side=BRASS); box(M,x-1.6,925,x+1.6,942,.18,.34,MET,taper=.02)
    mark('bridge'); soap or raised(M,CTRL,-.02,.08,g,.03); [drum(M,x,y,.385,.06,.55,14,KN,KS,.94) for x,y in KNOBT]; x,y=SWT; tube(M,[(X(x),.05,Z(y)),(X(x),.34,Z(y+3)),(X(x),.62,Z(y+5))],[.06,.14,.20],TIP,6); mark('controls')
    for (x,y),(dx,dy) in(((336,659),(-.1,-1)),((428,1070.5),(0,1))): tube(M,[(X(x+dx*d),-.8,Z(y+dy*d)) for d in(0,6,7,10)],[.10,.10,.23,.23],MET,5)
    (x,y),=xy('577,1018'); tube(M,[(X(x-4),-.8,Z(y-3)),(X(x+2),-.8,Z(y+1))],.34,MET,7); mark('strap buttons and socket'); return done(M,C)
def strings(what='silver'):
    o=setup(what); L=[]
    for i in range(6): a=(i/5-.5)*2; w=.045-.005*i; n=(X(428+a*17),.76,Z(NUT)); b=(X(428.5+a*27),.76,Z(921+10*(o.pu=='soap'))); t=(X(428.5+a*27),.14,Z(937+10*(o.pu=='soap'))); x,y=POSTST[i]; L+=[(n,b,w),(b,t,w),(n,(X(x),o.top+.32,Z(y)),w)]
    return L
def paisley_back(f): # the cloth again, whole where the front's hardware hid it
    gx,gy=grid(); roll=lambda dx,dy:np.roll(f,(int(-dy*K),int(-dx*K)),(0,1)); m=lambda *B:layer(lambda q,p:[q.rectangle(p([(a,b),(d,e)]),fill=255) for a,b,d,e in B],1.2); g=mix(f,roll(-80,8),m((386,850,470,950))); g=mix(g,roll(-195,0),m((500,844,541,1018))); return mix(g,roll(-95,250),m((376,684,478,788)))
def front(o):
    gx,gy=grid(); sh=gx.shape; one=np.ones((*sh,3),'f4'); f=coat(o,BODY); f=f if o.name!='silver' else f*.45+.55*c(182,184,188); m=one*c(*o.metal)*(1+.08*np.sin(gx*.07+gy*.04))[...,None]; ring=lambda P,w=1.1:np.clip(poly(P,.2)-poly(rng(P,w),.2),0,1); sd=lambda Ps,b=1.3:layer(lambda q,p:[q.polygon(p([(x+1.5,y+2.4) for x,y in P]),fill=255) for P in Ps],b)
    if o.bare: f=worn(o,f)
    if o.pu=='soap':
        R=lambda B:[(B[0],B[1]),(B[2],B[1]),(B[2],B[3]),(B[0],B[3])]; f=mix(f,f*.4,sd([HARD]+[R(B) for B in SOAP])*.6); f=mix(f,m,poly(HARD,.2)); f=mix(f,m*1.3,ring(HARD,1.1)*.7); f=mix(f,c(20,20,22),layer(lambda q,p:q.rectangle(p([(396,941),(461,957)]),fill=255),.5)*.8); f=holes(f,[(394.5,920),(462.5,920),(394.5,956),(462.5,956)],2.3,(120,120,122))
        f=mix(f,c(18,18,19),dots(KNOBT,7.5,.8)); f=mix(f,c(6,6,7),layer(lambda q,p:q.line(p([(520.5,869),(520.5,901)]),fill=255,width=int(3*K)),.2)); return holes(f,[(520.5,864),(520.5,906)],2.2,(60,60,64))
    if o.art_g: f=mix(f,f*.4,sd([GUARDT])*.5); g=art(o.art_g).mean(-1); g=np.clip(.5+(g-np.median(g[poly(GUARDT,.1)>.5])-.02)*(1.9 if o.name=='silver' else 1.45)+(.06 if o.name=='silver' else -.06),.05,.93); f=mix(f,g[...,None]*c(244,250,255),poly(GUARDT,.2)); f=mix(f,c(150,152,156),ring(GUARDT,1.)*.8)
    elif o.guard: dark=sum(o.guard)<200; f=mix(f,f*.45,sd([GUARDT])*.6); f=mix(f,one*c(*o.guard)*(1+.02*noise(sh,(30,30),5))[...,None],poly(GUARDT,.2)); f=mix(f,c(178,178,174) if o.pu=='hh' else c(70,70,74) if dark else c(*[v*.62 for v in o.guard]),ring(GUARDT,1.1)*.85)
    else: f=mix(f,c(*getattr(o,'edge',(150,214,236))),ring(GUARDT,1.1)*.6)
    if o.pu=='hh':
        box_=lambda B:[(B[0],B[1]),(B[2],B[1]),(B[2],B[3]),(B[0],B[3])]; f=mix(f,f*.35,sd([SHORT,CTRL]+[box_(B) for B in PUPS])*.8); f=holes(f,SCREWT,2.3,(96,96,100)); f=mix(f,one*c(26,26,29),poly(SHORT,.2)); f=mix(f,c(76,76,82),ring(SHORT,1.1)*.9); f=holes(f,[(428.5+(i/5-.5)*54,908) for i in range(6)],2.2,(90,90,95))
        f=mix(f,one*c(26,26,29),poly(CTRL,.2)); f=mix(f,c(76,76,82),ring(CTRL,1.1)*.9); f=mix(f,c(6,6,7),layer(lambda q,p:q.line(p([(521,872),(521,898)]),fill=255,width=int(2*K)),.2)); return holes(f,[(521,856),(521,866),(521,905),(521,1006)],2.2,(90,90,95))
    N=pill(427.5,759.5,65,15,6); f=mix(f,f*.35,sd([PLATE,CTRL]+([N] if o.necked else []))*.7); f=holes(f,SCREWT,2.3,(190,186,178))
    if o.necked: f=mix(f,c(14,14,16),poly([tuple(p) for p in inset(N,-1.1)[0]],.2)); f=mix(f,m*(1.06-.012*(gy-752)[...,None]),poly(N,.2)); f=mix(f,c(250,250,252),ring(N,1.4)*.6)
    f=mix(f,m,poly(PLATE,.2)); f=mix(f,m*1.2,ring(PLATE,1.2)*.7); P=coil(*LEAD,77,21); f=mix(f,c(70,70,74),poly([tuple(p) for p in inset(P,-1.3)[0]],.3)*.8); f=mix(f,one*c(20,20,22),poly(P,.2)); f=mix(f,c(60,60,64),ring(P,1.4)); f=mix(f,c(158,157,152),dots(turned([((i/5-.5)*55,0) for i in range(6)],*LEAD),2.8)); f=holes(f,turned([(0,-14.5),(-27,14),(20,15)],*LEAD),2.3); f=holes(f,[(396,931),(419,931),(440,931),(462,931)],2.4); f=mix(f,c(14,14,15),dots([(428.5+(i/5-.5)*54,938.5) for i in range(6)],1.9))
    p_=one*c(*o.plate)*(1+.08*np.sin(gy*.05))[...,None]; f=mix(f,p_,poly(CTRL,.2)); f=mix(f,np.clip(p_*1.25+.06,0,1),ring(CTRL,1.1)*.7); f=mix(f,c(12,12,13),layer(lambda q,p:q.line(p([(521,872),(521,898)]),fill=255,width=int(2*K)),.2)); return holes(f,[(521,856),(521,866),(521,905),(521,1006)],2.2)
def worn(o,f): # bare ash where the arm lay, a rim of thin paint round it
    sh=f.shape[:2]; w=grain(sh,(222,176,118),'ash',23); n=noise(sh,(5,5),9); bare=np.zeros(sh,'f4'); rim=bare.copy()
    for P in o.bare: d=distance_transform_edt(poly(P,.1)<.5)/K; bare=np.maximum(bare,np.clip((1.6+1.1*n-d)*3,0,1)); rim=np.maximum(rim,np.clip((6+2*n-d)*.6,0,1))
    f=mix(f,f*.72+.28*c(198,190,150),rim); return mix(f,w,bare)
def rear(o):
    if o.pu=='soap': f=coat(NS(**{**o.__dict__,'art':None,'kind':'plain'}),BODY)
    else: f=(coat(o,BODY) if o.name!='silver' else coat(o,BODY)*.45+.55*c(182,184,188)) if not o.art else art(o.art) if o.name=='pink' else paisley_back(art(o.art))
    n=[(403,697),(453,697),(453,741),(403,741)]; f=mix(f,f*.45,poly([tuple(p) for p in inset(n,-1.3)[0]],.5)); f=mix(f,np.ones_like(f)*c(*o.metal),poly(n,.3)); f=holes(f,[(x+a,y+e) for (x,y),(a,e) in zip(n,((6,6),(-6,6),(-6,-6),(6,-6)))],2.1); L=[(428.5+(i/5-.5)*54,934) for i in range(6)]; f=mix(f,c(190,191,196) if o.pu!='hh' else c(50,50,54),dots(L,4)); return mix(f,c(14,14,15),dots(L,1.7))
def soapbar(q,w,h,im): # black, its six screws along one side
    q.rectangle((0,0,w,h),fill=(17,17,19)); q.rectangle((0,0,w,h),outline=(50,50,54),width=8); [q.ellipse((x*w-14,y*h-14,x*w+14,y*h+14),fill=(56,56,60)) for x in(.045,.955) for y in(.12,.5,.88)]; q.rounded_rectangle((.115*w,.08*h,.885*w,.92*h),30,fill=(25,25,28),outline=(60,60,65),width=8); [q.ellipse((w*(.5+(i/5-.5)*.585)-17,.26*h-17,w*(.5+(i/5-.5)*.585)+17,.26*h+17),fill=(112,111,110),outline=(6,6,7),width=5) for i in range(6)]
def paint(what='silver',size=512):
    o=setup(what); h,hb=heads(o); s=Sheet(); s.put(front(o),o.FR,FRONT); s.put(rear(o),o.BK,REAR); s.put(h,o.HF,FACE1); s.put(hb,o.HB,FACE2); lettering(o,s); boarded(o,s); fittings(o,s); b=o.brass; s.flat(SIDE,tuple(int(v*.95) for v in(o.edge if o.kind=='burst' else o.coat))); s.flat(EXTRA,tuple(int(v*.95) for v in o.neck))
    if o.pu=='soap': s.part(PU,soapbar); s.flat(NUTB,(26,26,28)); o.brass=b=(150,149,150); s.metal(BRASS,(120,119,120))
    if o.pu=='hh': return s.out(size)
    hi=(150,150,153) if o.pu=='soap' else (212,213,218); s.part(KN,lambda q,w,h_,im:[q.rectangle((0,0,w,h_),fill=(150,151,156)),q.ellipse((6,6,w-6,h_-6),fill=hi,outline=(120,121,126),width=8),q.ellipse((.14*w,.14*h_,.86*w,.86*h_),outline=tuple(v+24 for v in hi),width=10)]); s.part(KS,lambda q,w,h_,im:[q.rectangle((0,0,w,h_),fill=(190,191,196))]+[q.line((x,0,x,h_),fill=(98,99,104) if x%20 else (236,237,240),width=5) for x in range(0,w,10)])
    if o.pu=='soap': return s.out(size)
    s.part(TP,lambda q,w,h_,im:[q.line((0,y,w,y),fill=tuple(int(min(255,v*(.6+.6*np.sin(y/h_*np.pi)))) for v in b)) for y in range(h_)]); s.metal(BRASS,tuple(int(v*.8) for v in b)); return s.out(size)
if __name__=='__main__': m=model(); print(m.count,'triangles',len(m.f),'uv',m.v['uv'].min(0),m.v['uv'].max(0))
