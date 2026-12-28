"""Brian May's Red Special, as he and his father built it: a fireplace's mahogany, three Burns pickups, six switches, a roller bridge and a tremolo of its own.
Built from nothing, traced from a photo of a faithful copy. python redspecial.py counts it"""
from shapes import *
NUT=268; G=.971; r_=lambda P:[(428+(y-426.8)*G,NUT+(952-x)*G) for x,y in P]; h_=lambda P:r_([(940+x/5,375+(y-1290)/5) for x,y in P]) # as measured on the photo, neck to the right; its headstock enlarged 5 times
BODY=r_([(524,399),(520,388),(518,378),(521,369),(530,359),(543,348),(555,338),(561,327),(560,316),(554,309),(544,306),(530,306.5),(514,311),(500,317),(485,325),(472,331),(460,333.5),(448,331),(436,324),(424,313),(412,302),(398,289),(382,276),(364,265),(344,257.5),(324,254),(304,253.5),(284,255.5),(262,261),(240,270.5),(218,285),(198,303),(181,325),(167,350),(157,378),(151.5,408),(150.5,440),(154,470),(162,500),(175,528),(192,553),(212,574),(235,591),(260,603),(285,610),(310,612),(335,609.5),(358,602),(380,590.5),(400,576),(418,560.5),(434,546),(446,536),(458,532),(470,532.5),(484,537),(498,541.5),(510,542.5),(517,539.5),(520,532),(518.5,521),(513,508),(508,494),(507,482),(510,471),(517,462),(524,455.5)])
GUARD=r_([(508,399),(504,385),(506,370),(512,357),(522,346),(535,335),(544,326),(548,319),(535,317),(520,320),(505,326),(490,334),(470,344),(450,352),(425,361),(400,367.5),(370,372),(345,374.5),(328,376),(318,381),(313,390),(311,405),(310,440),(309,460),(307,478),(302,490),(296,497),(288,505),(278,509),(268,511),(255,510.5),(240,507.5),(225,503),(212,499),(203,498),(194,500),(187,507),(184,516),(186,526),(193,538),(205,552),(218,565),(232,577),(248,587),(265,593.5),(285,597),(305,597),(325,593),(342,587),(360,578),(380,564),(398,549),(412,538),(425,526),(440,518),(455,514),(468,514),(480,517),(495,523),(508,527),(506,518),(500,506),(497,493),(495,480),(496,468),(500,459),(505,455)])
MOON=r_([(258,375),(266,376),(273,383),(274,390),(271,396),(267,401),(267,456),(270,466),(270,474),(266,481),(258,483),(245,481),(232,475),(222,466),(213,453),(208,440),(207,427),(210,413),(216,400),(226,389),(238,381),(248,377)])
HEAD=h_([(100,1440),(180,1440),(250,1428),(300,1405),(345,1380),(385,1367),(430,1367),(500,1385),(700,1425),(860,1455),(915,1475),(945,1505),(960,1540),(960,1580),(945,1615),(915,1642),(870,1660),(700,1700),(500,1742),(440,1746),(390,1738),(340,1715),(290,1690),(240,1672),(180,1662),(100,1662)])
POSTS=h_([(415,1428),(598,1467),(778,1507),(785,1605),(608,1640),(430,1680)]); BUTTONS=h_([(415,1318),(598,1352),(778,1390),(790,1725),(620,1762),(440,1795)])
COVER=h_([(108,1492),(250,1503),(330,1533),(366,1547),(366,1555),(330,1567),(250,1597),(108,1608)])
PICKUPS=r_([(460,427),(405,427),(351,426.5)]); KNOBS=r_([(204,521),(231,551)]); SWITCHES=r_([(258.5,539),(290,532),(321.5,525),(257.5,568),(289,562),(321,555)]); SCREWS=r_([(535,322),(410,376),(335,384),(491,512),(337,578),(211,428)])
(_,SADDLE),(_,BAR),(_,END)=r_([(328,427),(257,427),(481,427)]); FR,BK,HF,HB=fit(BODY,FRONT),fit(BODY,REAR),fit(HEAD,FACE1),fit(HEAD,FACE2); HTOP=lambda y:.42+min(0,(y-254))*S*.18
def model():
    M=Mesh(); C={}; mark=lambda n:C.__setitem__(n,len(M.f)-sum(C.values()))
    slab(M,BODY,lambda y:0,lambda y:-1.6,FR,BK,.09,[(0,CREAM),(.20,SIDE),(1.42,CREAM)]); mark('body'); slab(M,HEAD,HTOP,lambda y:HTOP(y)-.5,HF,HB,.05,[(0,SIDE)]); mark('headstock'); neck(M,21.8,28.2,NUT-4,END,DARK); mark('neck')
    box(M,428-21.8,NUT-11,428+21.8,NUT-4,.3,.72,BLACK,taper=.03); plate(M,COVER,HTOP,lambda y:HTOP(y)+.05,HF,BLACK); mark('nut and rod cover'); [tuner(M,p,b,HTOP(p[1]),PEARL,.95) for p,b in zip(POSTS,BUTTONS)]; mark('tuners')
    plate(M,GUARD,-.02,.09,FR,BLACK); plate(M,MOON,-.02,.09,FR,BLACK); mark('guard and tail plate')
    for x,y in PICKUPS: # a round-ended cover, its top from the pickup's picture
        P=pill(x,y,77,24,7); t=ears(P); _,o=inset(P,.1); I=inset(P,1.1)[0]; at=lambda q:(PU[0]+(q[0]-x+39)/78*(PU[2]-PU[0]),PU[1]+(q[1]-y+12)/24*(PU[3]-PU[1])); a=[M.v((X(q[0]),.42,Z(q[1])),(0,1,0),at(q)) for q in I]; [M.tri(*(a[i] for i in q)) for q in t]
        r=[[M.v((X(q[0]),h,Z(q[1])),(-o[k][0],n,-o[k][1]),mid(MET)) for k,q in enumerate(R)] for R,h,n in((I,.42,1),(P,.36,.3),(P,.02,0))]; [M.quad(p[k],p[(k+1)%len(P)],q[(k+1)%len(P)],q[k]) for p,q in zip(r,r[1:]) for k in range(len(P))]
    mark('pickups')
    for i in range(6): x=428+(i/5-.5)*53; box(M,x-4.9,SADDLE-8.5,x+4.9,SADDLE+8,.05,.60,TP,taper=.05,side=MET)
    box(M,428-30,BAR-4,428+30,BAR+3.5,.05,.52,BR,taper=.03,side=MET); mark('bridge and tail')
    for x,y in KNOBS: drum(M,x,y,.68,.07,.16,14,KN,KS,.97); drum(M,x,y,.36,.16,.56,10,KN,KS,.94)
    mark('knobs')
    for x,y in SWITCHES: box(M,x-8.4,y-4.4,x+8.4,y+4.4,.07,.12,DARK,side=DARK); box(M,x-7.4,y-3.8,x+1.4,y+3.8,.1,.38,CREAM,taper=.04)
    A=r_([(250,466),(270,478),(286,490),(298,502),(311,507),(383,530)]); H=[.42,.62,.86,1.0,1.02,.98]; tube(M,[(X(x),h,Z(y)) for (x,y),h in zip(A,H)],.085,MET,4); A=r_([(383,530),(392,532.8),(405,537),(417,541)]); tube(M,[(X(x),h,Z(y)) for (x,y),h in zip(A,(.98,.97,.95,.93))],[.10,.19,.19,.09],CREAM,6)
    drum(M,*r_([(250,466)])[0],.33,.08,.55,8,EXTRA,EXTRA,.7); mark('switches and arm')
    for (x,y),(dx,dy) in zip(r_([(561,325),(152,433)]),((0,-1),(0,1))): tube(M,[(X(x),-.8,Z(y)),(X(x),-.8,Z(y+dy*8)),(X(x),-.8,Z(y+dy*9)),(X(x),-.8,Z(y+dy*12))],[.10,.10,.24,.24],MET,6)
    mark('strap buttons'); return done(M,C)
def strings():
    L=[]
    for i in range(6):
        a=(i/5-.5)*2; w=.045-.005*i; n=(X(428+a*18.6),.76,Z(NUT-3)); b=(X(428+a*26.5),.80,Z(SADDLE)); t=(X(428+a*26.5),.55,Z(BAR)); x,y=POSTS[i]; L+=[(n,b,w),(b,t,w),(n,(X(x),HTOP(y)+.32,Z(y)),w)]
    return L
def paint(size=512):
    gx,gy=grid(); H,W=gx.shape; n1,n2=rough(1,(9,.6),(24,.4)),rough(2,(40,.5),(120,.5)); one=np.ones((H,W,3),'f4'); u=gx*.55+gy*.35; sheen=np.exp(-((u-575+12*n1)/22)**2)
    # mahogany: short dark pores along the grain, under a deep red
    r=np.random.default_rng(3); pores=layer(lambda d,p:[d.line(p([(x,y),(x+r.uniform(-.5,.5),y+l)]),fill=int(r.integers(70,230)),width=int(r.integers(1,4))) for x,y,l in zip(r.uniform(OX,OX+CW,30000),r.uniform(OY,OY+CH,30000),r.uniform(3,17,30000))],.12)
    band=np.sin(gx/5.5+.9*n1+gy*.004)*.5+.5; wood=one*c(158,32,18)*(.84+.20*band+.03*n2)[...,None]; wood=mix(wood,c(58,10,9),pores*.62); wood=wood+(sheen*.07)[...,None]
    f=one*c(238,234,222); f=mix(f,wood,poly(rng(BODY,3.4))); shade=layer(lambda d,p:[d.polygon(p([(x+1.5,y+2.5) for x,y in P]),fill=255) for P in(GUARD,MOON)],1.6); f=mix(f,c(22,5,5),shade*.75); guard=np.maximum(poly(GUARD,.2),poly(MOON,.2)); f=mix(f,one*c(15,15,18)+(sheen*.10)[...,None],guard)
    f=mix(f,c(44,45,50),np.clip(sum(poly(pill(x,y,92,38),.3)-poly(pill(x,y,90,36),.3) for x,y in PICKUPS),0,1)*guard); f=mix(f,c(3,3,4),sum(poly(pill(x+1,y+1.5,80,26),1.2) for x,y in PICKUPS).clip(0,1)*.8)
    f=mix(f,c(70,70,74),dots(SCREWS,3.6)); f=mix(f,c(232,232,235),dots(SCREWS,2.7)); f=mix(f,c(90,90,94),dots(SCREWS,.9)); f=mix(f,c(2,2,3),dots([(x+1,y+1.5) for x,y in KNOBS],17.5,1.2)*.8)
    b=one*c(238,234,222); b=mix(b,wood,poly(rng(BODY,3.4))); (x0,y0),(x1,y1)=(428-33,SADDLE-46),(428+33,SADDLE+62); q=lambda g:layer(lambda d,p:d.rounded_rectangle(p([(x0-g,y0-g),(x1+g,y1+g)]),12,fill=255),.3); b=mix(b,c(40,8,8),q(1.6)); b=mix(b,c(17,17,20),q(0)); b=mix(b,c(205,205,210),dots([(x0+5,y0+5),(x1-5,y0+5),(x0+5,y1-5),(x1-5,y1-5),(x0+5,(y0+y1)/2),(x1-5,(y0+y1)/2)],2.4))
    h=mix(wood*1.02,c(70,12,10),np.clip(poly(rng(HEAD,-2))-poly(rng(HEAD,1.2)),0,1)*.6); h=mix(h,one*c(16,16,19),poly(COVER,.2)); h=mix(h,c(225,225,228),dots(h_([(350,1551)]),2.0)); hb=wood*.95; [hb:=mix(hb,c(*v),dots(POSTS,g)) for g,v in((9.5,(90,90,94)),(8,(204,204,208)),(3,(110,110,114)))]
    s=Sheet(); s.put(f,FR,FRONT); s.put(b,BK,REAR); s.put(h,HF,FACE1); s.put(hb,HB,FACE2)
    def inlay(d,fr,w,h_,im):
        for n in(3,5,7,9,12,15,17,19,21,24):
            m=(fr[n]+fr[n-1])/2
            for y in((.27,.73) if n in(7,19) else (.24,.5,.76) if n in(12,24) else (.5,)): d.ellipse((m-23,h_*y-23,m+23,h_*y+23),fill=(236,236,234))
        d.line((fr[0]+34,0,fr[0]+34,h_),fill=(206,206,202),width=11) # the zero fret
    s.part(BOARD,board(SADDLE-NUT,END-NUT+4,24,inlay,wood=(22,20,21),edge=None)); s.round((112,20,14),70)
    def pickup(d,w,h_,im):
        im.paste(Image.fromarray((np.clip(.90+.10*np.sin(np.mgrid[0:h_,0:w][0]/70+.6),0,1)[...,None]*np.array([232,233,237])).astype('u1')))
        for i in range(6): x=w*(.5+(i/5-.5)*.675); d.ellipse((x-46,h_/2-58,x+46,h_/2+58),fill=(120,121,126)); d.ellipse((x-41,h_/2-53,x+41,h_/2+53),fill=(12,12,14)); d.arc((x-30,h_/2-40,x+30,h_/2+40),190,290,fill=(80,80,86),width=9)
    s.part(PU,pickup); s.metal(BR,(222,223,228)); s.part(TP,lambda d,w,h_,im:(d.rectangle((0,0,w,h_),fill=(214,215,220)),d.rectangle((0,0,w,h_),outline=(66,66,72),width=20),d.rectangle((w*.30,h_*.1,w*.70,h_*.62),fill=(70,70,76)),d.ellipse((w*.36,h_*.16,w*.64,h_*.56),fill=(238,238,242)),d.ellipse((w*.40,h_*.70,w*.60,h_*.92),fill=(90,90,96))))
    def knob(d,w,h_,im):
        a=np.arctan2(*(np.mgrid[0:h_,0:w]-w/2.)); im.paste(Image.fromarray(((.80+.14*np.cos(2*a+.8)+.05*np.cos(4*a))[...,None]*np.array([236,237,241])).clip(0,255).astype('u1'))); d.ellipse((4,4,w-4,h_-4),outline=(150,150,156),width=8); d.ellipse((w*.24,h_*.24,w*.76,h_*.76),outline=(168,168,174),width=6); d.ellipse((w*.60,h_*.08,w*.68,h_*.16),fill=(190,40,40))
    s.part(KN,knob); s.metal(KS); s.metal(MET); s.flat(DARK,(20,20,22)); s.flat(CREAM,(242,239,230)); s.flat(BLACK,(14,14,16)); s.metal(EXTRA,(214,170,84)); s.pearl(PEARL); s.flat(SIDE,(122,22,15)); return s.out(size)
if __name__=='__main__': m=model(); print(m.count,'triangles',len(m.f),'uv',m.v['uv'].min(0),m.v['uv'].max(0))
