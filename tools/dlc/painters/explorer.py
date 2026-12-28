"""The Gibson Explorer built anew, in place of GH2's own: straight pickups, a bridge with saddles, a headstock with its curve. GH2's five finishes and The Edge's.
Traced from Gibson's photos of its seventies model and of The Edge's 1976. python explorer.py counts it"""
from shapes import *; import logos
NUT,END,SADDLE=268,747,922; k_=.7694; e_=lambda P:[(428+(x-431.5)*k_,SADDLE+(y-646)*k_) for x,y in P]; h_=lambda P:[(428+(x-347.5)*.296,NUT+(y-868)*.296) for x,y in P]; b_=lambda P:e_([(683-(x-132)/1.11,267+(y-227)/1.111) for x,y in P]) # as measured on the photos: front, headstock, back
BODY=e_([(469,325),(473,342),(480,358),(490,373),(503,384),(517,389),(531,386),(546,376),(570,352),(600,319),(625,292),(641,275),(652,268),(663,268),(673,274),(678,284),(677,297),(661,352),(640,418),(615,492),(591,560),(585,578),(585,597),(591,618),(612,675),(640,749),(662,806),(665,820),(660,831),(648,840),(612,860),(560,887),(512,911),(458,933),(400,954),(330,974),(260,991),(200,1003),(145,1012),(136,1010),(132,1002),(136,989),(170,922),(210,843),(250,763),(290,688),(320,632),(335,604),(340,588),(339,572),(334,530),(328,480),(323,441),(324,430),(332,424),(350,418),(370,411),(385,402),(392,391),(395,375),(395,360)])
HEAD=h_([(274,868),(274,840),(268,810),(255,778),(237,750),(222,736),(205,724),(209,716),(300,593),(400,461),(500,328),(530,290),(552,267),(580,248),(610,235),(640,226),(665,222),(684,225),(697,235),(702,250),(699,267),(685,293),(662,322),(636,358),(607,402),(576,457),(548,512),(524,567),(503,622),(484,692),(463,752),(437,797),(424,827),(421,868)])
POSTS=h_([(280,686),(328,620),(375,555),(422,490),(472,427),(518,362)]); OUT=np.array([-.798,-.603])
GUARD=e_([(490,427),(512,421),(532,407),(562,380),(601,336),(638,293),(648,283),(656,281),(661,288),(655,311),(625,411),(590,521),(565,601),(543,667),(538,673),(500,673),(492,621),(490,560),(404,560),(404,484),(490,484)]); SCREWS=e_([(496,434),(560,382),(652,287),(614,415),(574,541),(533,666),(505,666),(409,523)])
MIDS=[e_([(431.5,y)])[0][1] for y in(452,591)]; TAIL=e_([(431.5,699)])[0][1]; KNOBS=e_([(559,699),(538,765),(516,829)]); SWITCH=e_([(610,357)])[0]; JACK=e_([(584,877)])[0]; BUTTONS=e_([(458,935)]); COVER=b_([(232,659),(292,855)])
BELL=h_([(305,843),(311,828),(317,800),(322,760),(327,705),(333,686),(345,666),(355,659),(359,649),(367,646),(376,650),(381,660),(393,672),(401,695),(401,720),(397,780),(396,820),(400,843),(375,843),(362,848),(349,850),(336,847),(325,843)])
HTOP=lambda y:.42+min(0,(y-258))*S*.21; FR,BK,HF,HB=fit(BODY,FRONT),fit(BODY,REAR),fit(HEAD,FACE1),fit(HEAD,FACE2)
# name, about, metal, pickups, knobs, guard, and in whose place
FINISH={'exp_ebony':('Ebony','','chrome','coils','black',1),'exp_nat':('Natural','','mixed','covers','gold',1),'exp_sun':('Custom Rising Sun','','chrome','coils','black',0),'exp_white':('Classic White','','chrome','coils','black',1),'exp_swirl':('Custom Cherry Swirl','','chrome','coils','black',1),
 'exp_edge':('Road-Worn Natural','Honey-brown wood, worn gold and a very long tour schedule.','gold','covers','caps',1)}
def turned(M,p,w,l,h0,h1,a,g,n): # an oval button standing off a slanted edge: p its middle, a its way out
    b=np.array([-a[1],a[0]]); R=[p+a*l*np.cos(t)+b*w*np.sin(t) for t in np.linspace(0,2*np.pi,n,endpoint=False)]; u=lambda c1,c2:(g[0]+15+12*c1,g[1]+15+12*c2); T=np.linspace(0,2*np.pi,n,endpoint=False)
    for y,s in((h1,1),(h0,-1)): m=M.v((X(p[0]),y+s*.05,Z(p[1])),(0,s,0),u(0,0)); r=[M.v((X(q[0]),y,Z(q[1])),(-.4*np.cos(t)*a[0],s,-.4*np.cos(t)*a[1]),u(np.cos(t),np.sin(t))) for q,t in zip(R,T)]; [M.tri(m,r[i],r[(i+1)%n]) for i in range(n)]
    for i in range(n): j=(i+1)%n; M.quad(*[M.v((X(R[q][0]),y,Z(R[q][1])),(-(R[q]-p)[0],0,-(R[q]-p)[1]),u(.9*np.cos(T[q]),.9*np.sin(T[q]))) for q,y in((i,h1),(j,h1),(j,h0),(i,h0))])
def model(what='exp_nat'):
    guard=FINISH[what][5]; M=Mesh(); C={}; mark=lambda n:C.__setitem__(n,len(M.f)-sum(C.values()))
    slab(M,BODY,lambda y:0,lambda y:-1.62,FR,BK,.11,[(0,SIDE)]); mark('body'); slab(M,HEAD,HTOP,lambda y:HTOP(y)-.5,HF,HB,.05,[(0,SIDE)]); mark('headstock'); neck(M,22.4,28.5,NUT,END,SIDE); mark('neck')
    box(M,428-22.4,NUT-5,428+22.4,NUT+1.5,.3,.70,CREAM,taper=.03); mark('nut')
    for p in POSTS: h=HTOP(p[1]); q=np.array(p); drum(M,*p,.27,h-.02,h+.08,8,MET,MET,1); drum(M,*p,.12,h+.08,h+.44,5,MET,MET,.9); e=q+OUT*20.5; tube(M,[(X(v[0]),h-.26,Z(v[1])) for v in(q+OUT*8,e-OUT*6)],.08,MET,3); turned(M,e,8.2,6.0,h-.36,h-.16,OUT,PEARL,8)
    mark('tuners'); logos.sheet_(M,h_([(601.4,292.5)])[0],(.723,-.691),42.4,lambda x,y:HTOP(y)+.03,logos.AT_GIBSON,rng(HEAD,2.4)); mark('name')
    if guard: plate(M,GUARD,-.02,.07,FR,CREAM); mark('guard')
    for y in MIDS: box(M,428-45,y-23,428+45,y+23,-.02,.24,EXTRA,taper=.03,side=DARK); box(M,428-34.5,y-17,428+34.5,y+17,.2,.44,PU,taper=.05,side=MET if FINISH[what][3]=='covers' else DARK)
    mark('pickups'); box(M,428-39,SADDLE-7.5,428+39,SADDLE+7.5,.16,.62,BR,taper=.05,side=MET); [drum(M,x,SADDLE+1,.27,-.02,.26,8,MET,MET,1) for x in(428-40,428+40)]
    box(M,428-40,TAIL-8,428+40,TAIL+8,.12,.42,TP,taper=.09,side=MET); [drum(M,x,TAIL,.34,-.02,.46,10,SW,MET,.95) for x in(428-44,428+44)]; mark('bridge and tail')
    for x,y in KNOBS: drum(M,x,y,.54,-.02,.44,12,KN,KS,.84)
    mark('knobs'); b=.07 if guard else 0; drum(M,*SWITCH,.27,b-.02,b+.13,8,MET,MET,.9); tube(M,[(X(SWITCH[0]),b+.1,Z(SWITCH[1])),(X(SWITCH[0]-3),b+.55,Z(SWITCH[1]-4))],[.08,.14],BLACK if FINISH[what][3]=='coils' else MET,5)
    (x,y),=BUTTONS; tube(M,[(X(x),-.8,Z(y)),(X(x+2),-.8,Z(y+5)),(X(x+2.4),-.8,Z(y+6)),(X(x+4),-.8,Z(y+10))],[.10,.10,.24,.24],MET,6); mark('switch and strap button'); return done(M,C)
def strings():
    L=[]
    for i in range(6):
        a=(i/5-.5)*2; w=.045-.005*i; n=(X(428+a*17.8),.76,Z(NUT)); b=(X(428+a*25.5),.74,Z(SADDLE)); t=(X(428+a*25.5),.44,Z(TAIL-6)); x,y=POSTS[i]; L+=[(n,b,w),(b,t,w),(n,(X(x),HTOP(y)+.32,Z(y)),w)]
    return L
def paint(what='exp_nat',size=512):
    _,_,metal,pick,knobs,guard=FINISH[what]; gx,gy=grid(); H,W=gx.shape; n1,n2=rough(1,(9,.6),(24,.4)),rough(2,(40,.5),(120,.5)); one=np.ones((H,W,3),'f4'); u=gx*.55+gy*.35; sheen=np.exp(-((u-575+12*n1)/22)**2); edge=what=='exp_edge'; wooden=what in('exp_nat','exp_edge')
    CHROME,GOLD=(212,214,219),(224,176,80); ST=GOLD if metal=='gold' else CHROME; TUNE=CHROME if metal=='chrome' else GOLD
    r=np.random.default_rng(3); pores=layer(lambda d,p:[d.line(p([(x,y),(x+r.uniform(-.6,.6),y+l)]),fill=int(r.integers(70,230)),width=int(r.integers(1,4))) for x,y,l in zip(r.uniform(OX,OX+CW,26000),r.uniform(OY,OY+CH,26000),r.uniform(3,18,26000))],.12)
    def mahogany(a,dark): # straight-grained: broad bands along it, and its pores
        band=np.sin(gx/13+.7*n1+gy*.003)*.5+.5; fine=np.sin(gx/2.6+1.6*n1)*.5+.5; return mix(one*c(*a)*(.88+.13*band+.06*fine+.03*n2)[...,None],c(*dark),pores*.55)
    if what=='exp_nat': top=mahogany((206,108,40),(120,48,18)); back=top; side=(158,72,28)
    elif edge: top=mahogany((176,96,38),(86,38,16)); back=mahogany((164,92,48),(88,42,20)); side=(118,58,24)
    elif what=='exp_ebony': top=back=one*c(13,13,15); side=(12,12,14)
    elif what=='exp_white': top=back=one*c(232,230,218); side=(226,224,212)
    elif what=='exp_sun': # rays from beside the middle knob
        x0,y0=520,1012; a=np.degrees(np.arctan2(gx-x0,-(gy-y0))); d=np.hypot(gx-x0,gy-y0); m=np.max([np.clip((6.1-np.abs((a-t+180)%360-180))*d/57/.7+.5,0,1) for t in(-1,-22,-47,-78,-105,-139,-175)],0)*np.clip((d-30)/.7,0,1); back=one*c(228,226,214); top=mix(one*c(214,14,14),back,m); side=(226,224,212)
    else: x0,y0=520,1005; d=np.hypot(gx-x0,gy-y0)+1; a=np.degrees(np.arctan2(gy-y0,gx-x0))+95*np.log(d/91)-215; m=np.clip((18-np.abs((a+36)%72-36))*d/57/.7+.5,0,1); top=mix(one*c(180,18,20),c(14,13,14),m); back=one*c(14,13,14); side=(13,12,13)
    gloss=(sheen*(.10 if what in('exp_ebony','exp_swirl') else .05))[...,None]; f=top+gloss; b=back+gloss
    if edge: # what fifty years of stages leave
        def scars(n,seed,x,y,l): q=np.random.default_rng(seed); return layer(lambda d,p:[d.line(p([(a,e),(a+g*np.cos(t),e+g*np.sin(t))]),fill=int(q.integers(90,230)),width=int(q.integers(1,4))) for a,e,g,t in zip(q.uniform(*x,n),q.uniform(*y,n),q.uniform(1,l,n),q.uniform(0,3.1,n))],.2)
        f=mix(f,c(224,158,88),scars(60,4,(330,560),(960,1130),7)*.6); (wx,wy),=e_([(458,534)]); e=((gx-wx)/20)**2+((gy-wy)/30)**2; b=mix(b,c(206,146,88),np.clip(1.5-e+.8*n1+.6*n2,0,1)*np.clip(.75+.6*n2,0,1)); b=mix(b,c(92,50,34),np.clip((.22-e/1.6+.10*n1)*7,0,1)*.9); b=mix(b,c(214,156,98),scars(80,5,(360,580),(700,1120),8)*.6)
        from scipy.ndimage import distance_transform_edt; d=distance_transform_edt(poly(BODY,.1)>.5)/K; wear=np.clip((n1*.9+n2*.6-1.15)*3,0,1)*np.clip((5-d)/3,0,1); f,b=mix(f,c(214,156,98),wear),mix(b,c(214,156,98),wear)
    if guard:
        G=poly(GUARD,.2); f=mix(f,f*.35,layer(lambda d,p:d.polygon(p([(x+1.3,y+2) for x,y in GUARD]),fill=255),1.3)*.8); f=mix(f,one*c(240,240,236)*(1+(.02*n2 if edge else 0*n2))[...,None],G); f=mix(f,c(176,176,174),np.clip(G-poly(rng(GUARD,1.1),.2),0,1)*.6)
        if edge: f=mix(f,c(150,140,124),scars(90,6,(440,520),(780,930),9)*G*.5)
        f=mix(f,c(120,116,104),dots(SCREWS,2.7)); f=mix(f,c(*(GOLD if wooden else CHROME))*.95,dots(SCREWS,2.1)); f=mix(f,c(80,74,64),dots(SCREWS,.7))
    sh=layer(lambda d,p:[d.rectangle(p([(x0,y0),(x1,y1)]),fill=255) for x0,y0,x1,y1 in [(428-46,y-23,428+48,y+26) for y in MIDS]+[(428-42,SADDLE-7,428+43,SADDLE+11),(428-46,TAIL-8,428+47,TAIL+12)]]+[d.ellipse(p([(x-13,y-12),(x+16,y+17)]),fill=255) for x,y in KNOBS],2); f=mix(f,f*.28,sh)
    (x0,y0),(x1,y1)=COVER; wide=lambda g:layer(lambda d,p:(d.line(p([(x0,y0),(x1,y1)]),fill=255,width=int(2*g*K)),[d.ellipse(p([(x-g,y-g),(x+g,y+g)]),fill=255) for x,y in COVER]),.3); b=mix(b,b*.45,wide(14.3)); b=mix(b,c(28,28,30) if not edge else c(62,58,58),wide(13)); b=mix(b,c(190,190,194),dots(COVER,2.3)); b=mix(b,c(60,60,64),dots(COVER,.8)); (x,y),=e_([(459,369)]); b=mix(b,c(*ST)*.7,dots([(x,y)],8)); b=mix(b,c(*ST),dots([(x,y)],6.4)); b=mix(b,c(*ST)*.45,dots([(x,y)],2))
    # headstock: black, the name along its slant, the bell over the rod with its bright line
    h=one*c(12,12,14)+(sheen*.05)[...,None]; 
    h=mix(h,c(232,222,190),poly(rng(BELL,-1.1),.15)); h=mix(h,c(15,15,17),poly(BELL,.15)); h=mix(h,c(*TUNE)*.85,dots(h_([(366,660),(349,839)]),1.6)); h=mix(h,h*.3,dots([(x+1,y+1.5) for x,y in POSTS],8,1.2)); hb=(back if wooden else one*c(*side))+gloss; [hb:=mix(hb,c(*TUNE)*v,dots(POSTS,g)) for g,v in((9.5,.55),(8,.95),(3,.5))]
    s=Sheet(); logos.gibson(s,(238,206,128) if wooden else (208,214,220),(13,13,15)); s.put(f,FR,FRONT); s.put(b,BK,REAR); s.put(h,HF,FACE1); s.put(hb,HB,FACE2)
    def inlay(d,fr,w,h_,im):
        for n in(3,5,7,9,12,15,17,19,21): [d.ellipse(((fr[n]+fr[n-1])/2-g,h_*y-g,(fr[n]+fr[n-1])/2+g,h_*y+g),fill=(232,232,226)) for g in(22 if n<15 else 18,) for y in((.27,.73) if n==12 else (.5,))]
    s.part(BOARD,board(SADDLE-NUT,END-NUT,22,inlay,wood=(48,30,27),edge=None)); s.round(tuple(int(v*(1.05 if wooden else 1)) for v in side),44 if what not in('exp_white','exp_sun') else 12)
    s.part(EXTRA,lambda d,w,h_,im:(d.rectangle((0,0,w,h_),fill=(17,17,19)),d.rectangle((0,0,w,h_),outline=(54,54,58),width=8),[d.ellipse((x*w-11,y*h_-11,x*w+11,y*h_+11),fill=tuple(int(v*.75) for v in ST)) for x,y in((.045,.12),(.955,.12),(.045,.88),(.955,.88),(.06,.5),(.94,.5))]))
    def pickup(d,w,h_,im):
        if pick=='coils':
            d.rectangle((0,0,w,h_),fill=(20,20,22))
            for a in(.04,.52): d.rounded_rectangle((.012*w,a*h_,.988*w,(a+.44)*h_),70,fill=(15,15,17),outline=(56,56,60),width=7); [(d.ellipse((x-27,y-27,x+27,y+27),fill=(120,120,124)),d.ellipse((x-22,y-22,x+22,y+22),fill=(212,212,216)),d.line((x-14,y+8,x+14,y-8),fill=(70,70,74),width=7)) for i in range(6) for x,y in((w*(.5+(i/5-.5)*.72),(a+.22)*h_),)]
        else:
            yy,xx=np.mgrid[0:h_,0:w]; g=.80+.17*np.sin(yy/h_*5+.6)+.05*np.cos(xx/w*6); a=np.array(ST)
            if edge: n=np.asarray(Image.fromarray(np.random.default_rng(8).normal(0,1,(26,52)).astype('f4')).resize((w,h_),Image.BICUBIC)); g=g*(1+.05*n)-.30*np.clip(n-1.1,0,1)
            im.paste(Image.fromarray((np.clip(g,0,1.12)[...,None]*a).clip(0,255).astype('u1'))); d.rectangle((0,0,w,h_),outline=tuple(int(v*.5) for v in ST),width=9)
            for i in range(6): x,y=w*(.5+(i/5-.5)*.72),h_*.28; d.ellipse((x-26,y-26,x+26,y+26),fill=tuple(int(v*.4) for v in ST)); d.ellipse((x-21,y-21,x+21,y+21),fill=tuple(int(v*.9) for v in ST)); d.line((x-14,y+8,x+14,y-8),fill=(56,46,30),width=8)
    s.part(PU,pickup)
    def bridge(d,w,h_,im):
        [d.line((0,y,w,y),fill=tuple(int(v*(.62+.36*np.sin(y/h_*np.pi))) for v in ST)) for y in range(h_)]; d.rectangle((.13*w,.16*h_,.87*w,.84*h_),fill=(38,34,32))
        for i in range(6): x=w*(.5+(i/5-.5)*.63); d.rectangle((x-36,.18*h_,x+36,.82*h_),fill=(150,146,140) if edge else ST,outline=(30,28,28),width=5); d.line((x,.18*h_,x,.82*h_),fill=(52,48,46),width=8)
        for x in(.06,.94): d.ellipse((x*w-44,h_/2-44,x*w+44,h_/2+44),fill=ST,outline=(80,72,60),width=8); d.ellipse((x*w-16,h_/2-16,x*w+16,h_/2+16),fill=(44,40,36))
    s.part(BR,bridge)
    def tail(d,w,h_,im):
        yy,xx=np.mgrid[0:h_,0:w]; g=(.62+.42*np.sin((yy/h_)**.8*np.pi))[...,None]; a=np.array(ST)*np.ones((h_,w,1))
        if edge: n=np.asarray(Image.fromarray(np.random.default_rng(9).normal(0,1,(10,60)).astype('f4')).resize((w,h_),Image.BICUBIC)); m=np.clip((.36-np.abs(xx/w-.5))*9+.9*n-.6*np.abs(yy/h_-.45)*2,0,1)[...,None]; a=a*(1-m)+np.array((168,166,162))*m
        im.paste(Image.fromarray((g*a).clip(0,255).astype('u1')))
    s.part(TP,tail); s.part(SW,lambda d,w,h_,im:(d.rectangle((0,0,w,h_),fill=tuple(int(v*.6) for v in ST)),d.ellipse((5,5,w-5,h_-5),fill=ST,outline=tuple(int(v*.5) for v in ST),width=8),d.line((w*.12,h_*.42,w*.88,h_*.58),fill=(60,48,30),width=26)))
    KC={'gold':((206,150,52),(250,226,150),(120,78,22)),'black':((20,20,22),(206,206,206),(8,8,9)),'caps':((20,20,22),(206,206,206),(8,8,9))}[knobs]
    def knob(d,w,h_,im):
        d.rectangle((0,0,w,h_),fill=KC[2]); m=w/2; e=lambda g,**k:d.ellipse((m-g*m,m-g*m,m+g*m,m+g*m),**k); e(.98,fill=KC[0])
        for i in range(11): a=np.radians(130+i*28); d.line((m+.76*m*np.cos(a),m+.76*m*np.sin(a),m+.92*m*np.cos(a),m+.92*m*np.sin(a)),fill=KC[1],width=9)
        e(.66,fill=KC[2]); e(.62,fill=KC[0])
        if knobs=='caps': yy,xx=np.mgrid[0:h_,0:w]; q=np.hypot(xx-m,yy-m)<.56*m; a=np.asarray(im).copy(); a[q]=(np.clip(.62+.30*np.sin((xx*.7+yy)/w*3.1-.5),0,1)[...,None]*np.array((206,210,204)))[q].astype('u1'); im.paste(Image.fromarray(a))
        else: e(.40,outline=tuple(int(v*.5+40) for v in KC[0]),width=6)
    s.part(KN,knob); s.part(KS,lambda d,w,h_,im:[d.rectangle((0,0,w,h_),fill=KC[0])]+[d.line((x,0,x,h_),fill=KC[2],width=5) for x in range(0,w,20)])
    s.metal(MET,TUNE if pick=='covers' and metal=='gold' else ST); s.flat(DARK,(17,17,19)); s.flat(CREAM,(238,236,226)); s.flat(BLACK,(14,14,16)); s.flat(SIDE,side); s.metal(PEARL,TUNE); return s.out(size)
if __name__=='__main__': m=model(); print(m.count,'triangles',len(m.f),'uv',m.v['uv'].min(0),m.v['uv'].max(0))
