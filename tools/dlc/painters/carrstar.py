"""Paul Stanley's star, that Steve Carr built him in 1980: crystals on a black star, one pickup, a bridge strung through the body.
Built from nothing, traced from the auction's photo. python carrstar.py counts it"""
from shapes import *; import logos
NUT=268; b_=lambda P:[(428+(y/3+130-275.6)*1.414,NUT+(897.5-(250+x/3))*1.414) for x,y in P]; h_=lambda P:[(428+(y-1246)/6*1.414,NUT+(12.5-x/6)*1.414) for x,y in P] # as measured on the photo, neck to the right, enlarged 3 and 6 times
BODY=b_([(1040,362),(950,334),(868,306),(858,294),(882,176),(897,66),(895,40),(884,26),(868,22),(850,29),(642,206),(626,211),(112,20),(90,20),(75,34),(75,55),(92,82),(350,424),(353,442),(300,494),(32,712),(18,733),(22,754),(42,766),(72,763),(512,640),(528,646),(722,900),(738,913),(760,912),(776,896),(822,562),(834,550),(940,524),(1040,503)])
half=[(95,1150),(150,1122),(190,1085),(214,1071),(240,1070),(540,1135),(720,1175),(822,1200),(848,1220)]; HEAD=h_(half+[(858,1246)]+[(x,2492-y) for x,y in half[::-1]])
P3,B3=[(295,1132),(440,1158),(575,1188)],[(310,1030),(450,1055),(585,1085)]; POSTS=h_(P3+[(x,2492-y) for x,y in P3[::-1]]); BUTTONS=h_(B3+[(x,2492-y) for x,y in B3[::-1]])
COVER=h_([(98,1180),(200,1196),(290,1222),(322,1240),(322,1252),(290,1270),(200,1296),(98,1312)]); KNOBS=b_([(405,553),(306,610),(203,663)]); SWITCH=b_([(797,188)])[0]
rect=lambda x0,y0,x1,y1:(b_([(x1,y0)])[0]+b_([(x0,y1)])[0]); PICKUP=rect(657,340,758,532); BRIDGE=rect(551,354,634,511); END=b_([(942,0)])[0][1]; SADDLE=NUT+644
FR,BK,HF,HB=fit(BODY,FRONT),fit(BODY,REAR),fit(HEAD,FACE1),fit(HEAD,FACE2); HTOP=lambda y:.42+min(0,(y-258))*S*.21
NAME=logos.Patch((428.5,113.8),(0,-1),27.5,29.5,(2,320,150,424)); COVERED=logos.Patch((428,236.2),(0,-1),54,32,(152,320,278,424))
def model():
    M=Mesh(); C={}; mark=lambda n:C.__setitem__(n,len(M.f)-sum(C.values()))
    slab(M,BODY,lambda y:0,lambda y:-1.65,FR,BK,.10,[(0,BLACK)]); mark('body'); slab(M,HEAD,HTOP,lambda y:HTOP(y)-.5,HF,HB,.05,[(0,BLACK)]); mark('headstock'); neck(M,21.2,30,NUT,END); mark('neck')
    box(M,428-21.5,NUT-6,428+21.5,NUT+1.5,.3,.70,CREAM,taper=.03); plate(M,COVER,HTOP,lambda y:HTOP(y)+.05,HF); NAME.lay(M,NAME.within(rng(HEAD,1.2)),lambda y:HTOP(y)+.03); COVERED.lay(M,COVERED.within(rng(COVER,.8)),lambda y:HTOP(y)+.075); mark('nut, rod cover and names'); [tuner(M,p,b,HTOP(p[1]),PEARL,.95) for p,b in zip(POSTS,BUTTONS)]; mark('tuners')
    box(M,*PICKUP,-.02,.44,PU,taper=.03,side=DARK); mark('pickup'); x0,y0,x1,y1=BRIDGE; box(M,x0,y0,x1,y1,-.02,.16,BR,taper=.03,side=MET)
    for i in range(6): x=428+(i/5-.5)*56; box(M,x-4.6,SADDLE-6,x+4.6,SADDLE+19,.14,lambda y:.62-.012*(y-SADDLE+6),TP,taper=.03,side=MET)
    mark('bridge')
    for x,y in KNOBS: drum(M,x,y,.50,-.02,.48,10,KN,KS,.86)
    mark('knobs'); drum(M,*SWITCH,.34,-.02,.12,8,DARK,DARK,.95); tube(M,[(X(SWITCH[0]),.05,Z(SWITCH[1])),(X(SWITCH[0]+3),.62,Z(SWITCH[1]-4))],[.10,.22],CREAM,5)
    for (x,y),(dx,dy) in zip(b_([(268,318),(1000,350)]),((3,14),(-12,6))): tube(M,[(X(x),-.8,Z(y)),(X(x+dx*.5-dy*.3),-.8,Z(y+dy*.6)),(X(x+dx),-.8,Z(y+dy)),(X(x+dx*.5+dy*.3),-.8,Z(y+dy*.6)),(X(x),-.8,Z(y))],.05,MET,3)
    mark('switch and strap loops'); return done(M,C)
def strings():
    L=[]
    for i in range(6):
        a=(i/5-.5)*2; w=.045-.005*i; n=(X(428+a*17),.76,Z(NUT)); b=(X(428+a*28),.80,Z(SADDLE)); t=(X(428+a*28),.32,Z(SADDLE+20)); x,y=POSTS[i]; L+=[(n,b,w),(b,t,w),(n,(X(x),HTOP(y)+.32,Z(y)),w)]
    return L
def star(x,y,r,turn=0,thin=.42): return [(x+(r if k%2==0 else r*thin)*np.sin(np.pi*k/5+turn),y-(r if k%2==0 else r*thin)*np.cos(np.pi*k/5+turn)) for k in range(10)]
def paint(size=512):
    gx,gy=grid(); H,W=gx.shape; n1=rough(1,(9,.6),(24,.4)); black=c(9,9,11); u=gx*.55+gy*.35; sheen=(np.exp(-((u-560+10*n1)/16)**2)*.45)[...,None]*c(30,31,36); one=np.ones((H,W,3),'f4')
    # front: crystals to within a black edge, and none under the neck
    f=one*black+sheen; inside=poly(rng(BODY,7.4))*(gy>END-1); xs,ys=[p[0] for p in BODY],[p[1] for p in BODY]; f=crystals(f,inside,min(xs),END-6,max(xs),max(ys))
    f=mix(f,c(4,4,6),layer(lambda d,p:[d.rectangle(p([(a-2,b),(e+3,g+4)]),fill=255) for a,b,e,g in(PICKUP,BRIDGE)],2)*.5)
    # back: black, the six holes the strings go through, the plate over the electrics
    b=one*black+sheen; fer=[(428+(i/5-.5)*56,SADDLE+12) for i in range(6)]; b=mix(b,c(196,197,202),dots(fer,4.6)); b=mix(b,c(20,20,22),dots(fer,2.2)); cav=b_([(120,650),(420,500),(470,560),(420,610),(160,700)])
    b=mix(b,c(52,52,56),poly(rng(cav,-1.2))); b=mix(b,c(17,17,19),poly(cav)); b=mix(b,c(170,170,174),dots(rng(cav,7),2.2))
    # headstock: black, a star with a blade for its tail, the maker's name in gold, a bright cover with writing on it
    h=one*black; h=mix(h,c(30,30,34),poly(rng(HEAD,.2))*(1-poly(rng(HEAD,1.5)))); (sx,sy),(tx,ty)=h_([(520,1246),(655,1246)]); pale=c(226,230,206); h=mix(h,pale,poly(star(sx,sy,8.5,0,.36),.15)); h=mix(h,pale,poly([(sx-1.7,sy-5),(sx+1.7,sy-5),(tx+.3,ty),(tx-.3,ty)],.1)); h=mix(h,pale,poly([(sx-.9,sy+4),(sx+.9,sy+4),(sx,sy+16)],.1))
    h=mix(h,one*c(204,206,211)*(1+.10*np.sin(gy/6))[...,None],poly(COVER,.2)); h=mix(h,c(80,80,84),dots(h_([(306,1246)]),1.6))
    hb=one*black; [hb:=mix(hb,c(*v),dots(POSTS,r)) for r,v in((9.5,(110,110,114)),(8,(200,200,205)),(3,(110,110,114)))]
    s=Sheet(); s.put(f,FR,FRONT); s.put(b,BK,REAR); s.put(h,HF,FACE1); s.put(hb,HB,FACE2)
    NAME.paint(s,(10,10,12),lambda shapes,pen,z:[pen(P,.62,(190,176,118)) for P in logos.CARR])
    AUTO=logos.grown(logos.SIGNED,.86,(426,229),(428.3,240)); COVERED.paint(s,(176,178,184),lambda shapes,pen,z:shapes(AUTO,(240,241,244)))
    def inlay(d,fr,w,h_,im):
        for n in(1,3,5,7,9,12,15,17,19,21):
            m=(fr[n]+fr[n-1])/2; q=1 if n<17 else .8
            for y in((.27,.73) if n==12 else (.5,)): d.polygon([(x,h_*y+(v-h_*y)) for x,v in star(m,h_*y,38*q,np.pi/2)],fill=(222,226,226))
    s.part(BOARD,board(644,END-NUT,22,inlay,wood=(38,29,26))); s.round((9,9,10))
    def pickup(d,w,h_,im): d.rectangle((0,0,w,h_),fill=(15,15,17)); d.rectangle((0,0,w,h_),outline=(46,46,50),width=8); d.rounded_rectangle((.09*w,.07*h_,.91*w,.93*h_),26,fill=(19,19,21),outline=(38,38,42),width=6); [d.ellipse((x*w-15,h_/2-15,x*w+15,h_/2+15),fill=(196,196,200),outline=(60,60,64),width=4) for x in(.045,.955)]; d.text((w*.5,h_*.5),'EMG',font=ImageFont.truetype('C:/Windows/Fonts/ariblk.ttf',78),fill=(176,178,182),anchor='mm')
    s.part(PU,pickup)
    def bridge(d,w,h_,im): im.paste(Image.fromarray((np.clip(.66+.2*np.sin(np.mgrid[0:h_,0:w][0]/40),0,1)[...,None]*np.array([214,216,221])).astype('u1'))); d.rectangle((0,0,w,h_),outline=(110,110,116),width=8); [d.ellipse((x*w-16,h_*.22-16,x*w+16,h_*.22+16),fill=(120,120,126)) for x in(.08,.36,.64,.92)]
    s.part(BR,bridge)
    def saddle(d,w,h_,im): d.rectangle((0,0,w,h_),fill=(212,213,218)); d.rectangle((0,0,w,h_),outline=(70,70,75),width=26); d.line((w*.5,0,w*.5,h_),fill=(60,60,64),width=60); d.ellipse((w*.36,h_*.55,w*.64,h_*.9),fill=(80,80,86))
    s.part(TP,saddle)
    def knob(d,w,h_,im): d.rectangle((0,0,w,h_),fill=(14,14,16)); m=w/2; d.ellipse((6,6,w-6,h_-6),fill=(20,20,23),outline=(66,66,72),width=9); d.ellipse((m*.42,m*.42,w-m*.42,w-m*.42),fill=(12,12,14),outline=(48,48,53),width=6); d.arc((m*.2,m*.2,w-m*.2,w-m*.2),200,300,fill=(120,122,130),width=9)
    s.part(KN,knob); s.part(KS,lambda d,w,h_,im:[d.rectangle((0,0,w,h_),fill=(22,22,25))]+[d.line((x,0,x,h_),fill=(58,58,64),width=5) for x in range(0,w,20)]); s.metal(MET); s.flat(DARK,(16,16,18)); s.flat(CREAM,(240,236,222)); s.flat(BLACK,(11,11,13)); s.metal(PEARL,(112,113,122))
    return s.out(size)
if __name__=='__main__': m=model(); print(m.count,'triangles',len(m.f),'uv',m.v['uv'].min(0),m.v['uv'].max(0))
