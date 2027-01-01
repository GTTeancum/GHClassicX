"""Eddie Riggs's Clementine from Brutal Legend: a black V under diamond plate, red pinstripes on both wings, its head and its back. Traced from a fan's faithful model of her. python clementine.py counts it"""
from strat import *
half=lambda R:[(428-x,y) for x,y in R]+[(428+x,y) for x,y in R[::-1]]
BODY=half([(30,1010),(94,1256),(172,1123),(62,784),(56,775),(42,768),(31,760),(28,738)]); HEAD=half([(12,61),(24.5,78),(39,103),(50,129),(42,149),(52,166),(54.5,218),(49,228),(38.5,241),(27,256),(21.5,269)][::-1])
HEAD=[(428-x,y) for x,y in [(21.5,269),(27,256),(38.5,241),(49,228),(54.5,218),(52,166),(42,149),(50,129),(39,103),(31,88.5),(24.5,78),(16.5,67.5),(8.5,60.5)]]+[(428,58)]+[(428+x,y) for x,y in [(8.5,60.5),(16.5,67.5),(24.5,78),(31,88.5),(39,103),(50,129),(42,149),(52,166),(54.5,218),(49,228),(38.5,241),(27,256),(21.5,269)]]
POSTS=[(428-39,210),(428-36,163),(428-27,117),(428+27,117),(428+36,163),(428+39,210)]; ROD=[(428-13,264),(428-21,243),(428-22,225),(428-19,202),(428-10,181),(428,170),(428+10,181),(428+19,202),(428+22,225),(428+21,243),(428+13,264)]
GUARD=[(428-40,771),(428+40,771),(428+53,787),(428+146,1080),(428+70,1054),(428+42,953),(428-36,941),(428-122,1018),(428-118,1000),(428-53,787)]; SCR=[(386,779),(470,779),(312,1008),(356,978),(401,937),(345,905),(476,958),(491,1040),(512,1060),(560,1070),(524,930),(498,850),(362,850)]
P1,P2=(391,777,465,807),(391,862,465,892); KNOBS=[(501,982),(526,982),(510,1020),(535,1024)]; FR,BK,HF,HB=fit(BODY,FRONT),fit(BODY,REAR),fit(HEAD,FACE1),fit(HEAD,FACE2); TOP=.20; END=745.5
FINISH={'black':('Black','Forged in a tour bus, sharpened in hell.')}
def model(what='black'):
    M=Mesh(); C={}; mark=lambda n:C.__setitem__(n,len(M.f)-sum(C.values())); top=lambda y:TOP
    slab(M,BODY,lambda y:0,lambda y:-1.5,FR,BK,.12,[(0,SIDE)]); mark('body'); slab(M,HEAD,top,lambda y:TOP-.55,HF,HB,.05,[(0,EDGE2)]); mark('headstock'); neck(M,21,28.2,NUT,END,EDGE); mark('neck'); box(M,407,NUT-5,449,NUT+1,.1,.68,NUTB,taper=.03); raised(M,ROD,.15,TOP+.07,HF,.03); mark('nut and cover')
    for i,(x,y) in enumerate(POSTS): s=-1 if i<3 else 1; tuner(M,(x,y),(x+s*33,y-2),TOP,PR,.95)
    mark('tuners'); raised(M,GUARD,-.02,.09,FR,.03)
    for B in(P1,P2): box(M,*B,.05,.40,PU,taper=.05,side=DK)
    mark('guard and pickups'); box(M,390,914,466,931,.25,.62,BR,taper=.05,side=DK); [drum(M,x,922.5,.33,-.02,.50,8,SW,DK,.95) for x in(386,470)]; box(M,392,955,464,969,.16,.56,KS,taper=.10,side=DK); [drum(M,x,962,.37,-.02,.60,8,SW,DK,.95) for x in(388,468)]; mark('bridge and tail')
    for x,y in KNOBS: drum(M,x,y,.50,.05,.20,14,DK,DK,.92); drum(M,x,y,.41,.20,.60,12,KN,DK,.90)
    mark('knobs')
    for (x,y),(dx,dy) in(((366,777),(-.5,-.85)),((338,1254),(-.3,1)),((504,1180),(-1,.26))): tube(M,[(X(x+dx*d),-.75,Z(y+dy*d)) for d in(0,6,7,10)],[.10,.10,.23,.23],MET,5)
    mark('strap buttons and socket'); return done(M,C)
def strings():
    L=[]
    for i in range(6): a=(i/5-.5)*2; w=.045-.005*i; n=(X(428+a*17),.76,Z(NUT)); b=(X(428+a*26),.78,Z(922.5)); t=(X(428+a*26),.50,Z(957)); x,y=POSTS[i]; L+=[(n,b,w),(b,t,w),(n,(X(x),TOP+.32,Z(y)),w)]
    return L
def plate_(sh): # steel trodden with raised bars, each square to the next
    gx,gy=grid(); f=np.ones((*sh,3),'f4')*c(176,172,166)*(1+.03*noise(sh,(1.2,1.2),4)+.05*noise(sh,(40,30),5))[...,None]; q_=11.5
    def bars(d_,p,o=0,g=1.):
        for j in range(int(360/q_)+1):
            for i in range(int(320/q_)+1):
                x,y=270+i*q_+o,745+j*q_+o; a=np.pi/4 if (i+j)%2 else -np.pi/4; ca,sa=np.cos(a),np.sin(a); d_.polygon(p([(x+ca*u-sa*v,y+sa*u+ca*v) for u,v in((-5.2*g,0),(-2.4,1.7*g),(2.4,1.7*g),(5.2*g,0),(2.4,-1.7*g),(-2.4,-1.7*g))]),fill=255)
    f=mix(f,c(84,80,78),layer(lambda d_,p:bars(d_,p,1.1),.35)*.85); return mix(f,c(236,234,230),layer(bars,.2))
def paint(what='black',size=512):
    gx,gy=grid(); sh=gx.shape; one=np.ones((*sh,3),'f4'); u=gx*.5-gy*.3; n1=rough(1,(9,.6),(24,.4)); ink=one*c(17,16,18); red=c(214,32,28); d=distance_transform_edt(poly(BODY,.1)>.5)/K; m=lambda n,x0,y0,q:art(n,x0,y0,q)[...,0]; ring=lambda P,w=1.1:np.clip(poly(P,.2)-poly(rng(P,w),.2),0,1)
    f=ink+(.07*np.exp(-((u-20+6*n1)/22)**2)+.06*np.exp(-((d-4)/2.2)**2))[...,None]; f=mix(f,red,m('clem_front',240,740,3)*poly(BODY,.1)*(1-poly(GUARD,.1))); b=ink+(.06*np.exp(-((u+40+6*n1)/26)**2)+.05*np.exp(-((d-4)/2.2)**2))[...,None]; b=mix(b,red,m('clem_back',240,740,3)*poly(BODY,.1))
    f=mix(f,f*.3,layer(lambda q,p:q.polygon(p([(x+1.4,y+2.2) for x,y in GUARD]),fill=255),1.)); f=mix(f,plate_(sh),poly(GUARD,.2)); f=mix(f,c(236,234,230),ring(GUARD,1.)*.7); f=mix(f,f*.35,layer(lambda q,p:[q.rectangle(p([(B[0]-1,B[1]),(B[2]+2.5,B[3]+3.5)]),fill=255) for B in(P1,P2)]+[q.ellipse(p([(x-12,y-10),(x+14,y+16)]),fill=255) for x,y in KNOBS]+[q.rectangle(p([(386,917),(472,934)]),fill=255)],1.6)*.75); f=holes(f,SCR,2.6,(52,52,56))
    n=[(412,752),(444,752),(444,784),(412,784)]; b=mix(b,one*c(178,176,172),poly(n,.3)); b=mix(b,c(70,70,74),ring(n,2)); sk=layer(lambda q,p:(q.ellipse(p([(420,758),(436,773)]),fill=255),q.rectangle(p([(424,770),(432,778)]),fill=255),q.polygon(p([(415,764),(421,771),(421,777)]),fill=255),q.polygon(p([(441,764),(435,771),(435,777)]),fill=255)),.3); b=mix(b,c(60,60,66),sk); b=mix(b,c(178,176,172),dots([(424.6,766),(431.4,766)],1.9)); b=mix(b,c(170,170,174),dots([(428,794)],5)); b=mix(b,c(30,30,32),dots([(428,794)],2.4)); maple=grain(sh,(232,206,158),'maple',31)
    h=ink+(.16*np.exp(-((gx-431)/8)**2)*np.exp(-((gy-90)/40)**2))[...,None]; h=mix(h,red*.9,m('clem_head',370,60,4)); h=mix(h,h*.5,poly([(x+.8,y+1) for x,y in ROD],.8)); h=mix(h,grain(sh,(54,36,32),'ash',5),poly(ROD,.2)); h=holes(h,[(428,178),(418,259),(438,259)],1.8); h=mix(h,c(150,150,154),np.clip(dots(POSTS,7.4)-dots(POSTS,5.6),0,1)); hb=maple.copy(); hb=mix(hb,hb*.5,layer(lambda q,p:[q.rounded_rectangle(p([(x-8,y-9),(x+8,y+10)]),12,fill=255) for x,y in POSTS],.6)); hb=mix(hb,one*c(176,177,182),layer(lambda q,p:[q.rounded_rectangle(p([(x-7,y-8.4),(x+7,y+8.4)]),10,fill=255) for x,y in POSTS],.3))
    s=Sheet(); s.put(f,FR,FRONT); s.put(b,BK,REAR); s.put(h,HF,FACE1); s.put(hb,HB,FACE2); inlay=lambda q,fr,w,h2,im:[q.ellipse(((fr[n]+fr[n-1])/2-15,y*h2-17,(fr[n]+fr[n-1])/2+15,y*h2+17),fill=(214,186,120)) for n in(3,5,7,9,12,15,17,19,21) for y in((.3,.7) if n==12 else (.5,))]
    s.part(BOARD,board(SADDLE-NUT,END-NUT,22,inlay,wood=(64,42,36),edge=None,wire=(204,203,198))); s.round((222,194,146),24); s.flat(EDGE,(214,186,138)); s.flat(NUTB,(238,236,228)); s.flat(SIDE,(15,15,17)); s.flat(EXTRA,(222,196,150)); s.metal(MET,(206,207,212)); s.metal(PR,(206,207,212)); s.flat(DK,(19,19,21))
    def soap(q,w,h2,im): q.rectangle((0,0,w,h2),fill=(20,20,22)); q.rounded_rectangle((4,4,w-4,h2-4),40,outline=(64,64,70),width=9); [(q.ellipse((x-24,h2/2-30,x+24,h2/2+30),fill=(176,175,170),outline=(6,6,7),width=6),q.line((x-15,h2/2,x+15,h2/2),fill=(50,50,52),width=6)) for x in(w*(.5+(i/5-.5)*.70) for i in range(6))]; [q.ellipse((x*w-16,h2/2-20,x*w+16,h2/2+20),fill=(90,90,94)) for x in(.06,.94)]
    s.part(PU,soap)
    def tom(q,w,h2,im):
        q.rectangle((0,0,w,h2),fill=(21,21,23)); q.rectangle((0,0,w,12),fill=(74,74,78))
        for i in range(6): x=w*(.5+(i/5-.5)*.70); q.rectangle((x-44,30,x+44,h2-24),fill=(50,50,54)); q.rectangle((x-44,h2*.42,x+44,h2*.52),fill=(120,120,124)); q.rectangle((x-9,20,x+9,h2-20),fill=(8,8,9))
    s.part(BR,tom); s.part(KS,lambda q,w,h2,im:[q.line((0,y,w,y),fill=(int(20+74*np.exp(-((y/h2-.35)/.14)**2)),)*3) for y in range(h2)])
    s.part(KN,lambda q,w,h2,im:[q.rectangle((0,0,w,h2),fill=(18,18,20)),q.ellipse((6,6,w-6,h2-6),fill=(22,22,24))]+[q.line((w/2+.97*w/2*np.sin(a),h2/2-.97*h2/2*np.cos(a),w/2+.80*w/2*np.sin(a),h2/2-.80*h2/2*np.cos(a)),fill=(230,230,226),width=10) for a in np.linspace(-2.5,2.5,11)]+[q.ellipse((.17*w,.17*h2,.83*w,.83*h2),fill=(206,190,174),outline=(120,108,98),width=7),q.arc((.24*w,.24*h2,.76*w,.76*h2),190,290,fill=(250,242,232),width=9)])
    s.part(SW,lambda q,w,h2,im:[q.rectangle((0,0,w,h2),fill=(24,24,26)),q.ellipse((8,8,w-8,h2-8),fill=(44,44,48),outline=(92,92,96),width=7),q.line((.15*w,.5*h2,.85*w,.5*h2),fill=(9,9,10),width=20)]); return s.out(size)
if __name__=='__main__': m=model(); print(m.count,'triangles',len(m.f),'uv',m.v['uv'].min(0),m.v['uv'].max(0))
