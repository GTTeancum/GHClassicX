"""A stock Dean ML: Dimebag's plan with the factory's parts on it (two half cream pickups, a fixed bridge, the strings through a V of metal) and its factory paints.
python ml79.py counts it"""
from shapes import *; from dean import BODY,HEAD,HTOP,POSTS as P6; from scipy.ndimage import distance_transform_edt
# name, about, colours from the middle out, how strong the flame, sides and back, what the metal is, knobs, the edge's line
FINISH={'black':('Classic Black','Black, cream edge, gold knobs. The one on the poster.',[(13,13,15)]*4,0,(12,12,14),'chrome','gold',(232,220,180)),
 'brazil':('Trans Brazilia','Flamed maple, honey to coffee to black.',[(226,122,38),(212,100,28),(120,44,14),(24,11,9)],.55,(56,22,14),'chrome','gold',(232,220,180)),
 'cherry':('Cherry Sunburst','Amber in the middle, cherry on every point.',[(240,170,60),(234,132,44),(196,34,24),(150,14,18)],.30,(120,16,18),'chrome','gold',(232,220,180)),
 'white':('Classic White','Clean, for now.',[(238,237,230)]*4,0,(234,233,226),'chrome','gold',(24,24,26)),
 'blue':('Black to Blue Fade','Midnight on one side, daylight on the other.',None,0,(11,11,13),'black','black',(232,234,236)),
 'slime':('Slime','Glows without being plugged in.',[(204,208,64),(182,202,52),(120,184,44),(70,146,36)],.62,(62,30,18),'black','black',(70,146,36))}
NUT,END,SADDLE=268,747,922; SCALE=SADDLE-NUT; POSTS=[P6[2],P6[1],P6[0],P6[3],P6[4],P6[5]]; BUTTONS=[(x+(-31 if x<428 else 31),y) for x,y in POSTS]
NECKPU,BRIDGEPU=(381,749,475,796),(381,846,475,893); VEE=[(428,944),(444,962),(502,1034),(428,989),(354,1034),(412,962)]; HOLES=[(428+(i/5-.5)*46,962+abs(i-2.5)*4.6) for i in range(6)]
KNOBS=[(491,970),(514,1010),(536,1050)]; SWITCH=(548,735); JACK=(577,1172)
FR,BK,HF,HB,VF=fit(BODY,FRONT),fit(BODY,REAR),fit(HEAD,FACE1),fit(HEAD,FACE2),fit(VEE,BR)
def model(what='black'):
    M=Mesh(); C={}; mark=lambda n:C.__setitem__(n,len(M.f)-sum(C.values()))
    slab(M,BODY,lambda y:0,lambda y:-1.62,FR,BK,.10,[(0,CREAM),(.22,SIDE)]); mark('body'); slab(M,HEAD,HTOP,lambda y:HTOP(y)-.5,HF,HB,.05,[(0,BLACK)]); mark('headstock'); neck(M,22.3,28.8,NUT,END); mark('neck')
    box(M,428-22.5,NUT-6,428+22.5,NUT+1.5,.3,.70,EXTRA,taper=.03); [tuner(M,p,b,HTOP(p[1]),PEARL,.95) for p,b in zip(POSTS,BUTTONS)]; mark('nut and tuners')
    box(M,*NECKPU,-.02,.40,PU,taper=.03,side=DARK); x0,y0,x1,y1=BRIDGEPU; box(M,x0,y0,x1,y1,-.02,.42,(PU[0],PU[3],PU[2],PU[1]),taper=.03,side=DARK); mark('pickups')
    box(M,384,SADDLE-9,472,SADDLE+9,.14,.62,TP,taper=.05,side=MET); [drum(M,x,SADDLE,.2,-.02,.3,6,MET,MET,1) for x in(388,468)]; plate(M,VEE,-.02,.10,VF); mark('bridge and V')
    for x,y in KNOBS: drum(M,x,y,.52,-.02,.46,10,KN,KS,.88)
    mark('knobs'); drum(M,*SWITCH,.26,-.02,.16,8,MET,MET,.9); tube(M,[(X(SWITCH[0]),.1,Z(SWITCH[1])),(X(SWITCH[0]+4),.62,Z(SWITCH[1]-5))],[.08,.15],EXTRA,5); drum(M,*JACK,.60,-.02,.07,12,SW,MET,.95)
    mark('switch and jack'); return done(M,C)
def strings():
    L=[]
    for i in range(6):
        a=(i/5-.5)*2; w=.045-.005*i; n=(X(428+a*17.5),.76,Z(NUT)); b=(X(428+a*25.5),.72,Z(SADDLE)); x,y=HOLES[i]; t=(X(x),.11,Z(y)); px,py=POSTS[i]; L+=[(n,b,w),(b,t,w),(n,(X(px),HTOP(py)+.32,Z(py)),w)]
    return L
def paint(what='black',size=512):
    _,_,cols,flame,back,metal,knobs,line=FINISH[what]; gx,gy=grid(); H,W=gx.shape; n1,n2=rough(1,(9,.6),(24,.4)),rough(2,(30,.6),(80,.4)); one=np.ones((H,W,3),'f4'); pale=metal=='chrome'; steel=(200,201,206) if pale else (30,30,33)
    body=poly(BODY,.1); d=distance_transform_edt(body>.5)/K; u=gx*.55+gy*.35; sheen=(np.exp(-((u-560+10*n1)/18)**2)*.5)[...,None]*c(26,27,31)
    if cols is None: m=np.clip((gx-385+(gy-950)*-.06+5*n1)/90,0,1); m=m*m*(3-2*m); f=mix(one*c(9,10,14),c(14,100,176),m)
    else:
        t=np.clip(1-(d-5)/48+.05*n1,0,1); f=np.stack([np.interp(t,(0,.35,.72,1),[v[k]/255 for v in cols]) for k in range(3)],-1).astype('f4')
        if flame: s=np.sin((gy+2.4*n1+.10*np.abs(gx-428))/2.6+1.6*n2)*.5+.5; f=f*(1-flame*.62*(s*(.75+.25*n1))[...,None]*(1-.6*t[...,None]))
    f=f+sheen*(.6 if what!='white' else 0); f=mix(f,c(*line),np.clip((5.0-d)/.8,0,1))
    shade=layer(lambda d_,p:[d_.rectangle(p([(a-1,b),(e+3,g+4)]),fill=255) for a,b,e,g in(NECKPU,BRIDGEPU,(384,913,472,931))]+[d_.polygon(p([(x+2,y+4) for x,y in VEE]),fill=255)]+[d_.ellipse(p([(x-13,y-12),(x+15,y+17)]),fill=255) for x,y in KNOBS],2.2); f=mix(f,f*.30,shade)
    # back: one colour, the string holes in a V, two pointed plates over the electrics
    b=one*c(*back)+sheen*(.8 if what!='white' else 0); b=b*(1+.05*n2[...,None]*(flame>0)); b=mix(b,c(*steel)*.95,dots(HOLES,4.4)); b=mix(b,c(14,14,15),dots(HOLES,2.0)); cav=[[(478,932),(512,925),(566,1060),(556,1086),(530,1080)],[(536,742),(560,712),(578,712),(570,745),(546,768)]]
    for P in cav: b=mix(b,c(60,60,64),poly(rng(P,-1.3))); b=mix(b,c(20,20,22),poly(P)); b=mix(b,c(150,150,154),dots(rng(P,5.5),1.8))
    # headstock: black, the winged name in the V's foot
    h=one*c(11,11,13)+sheen*.4; w=[(388,104),(389,116),(393,113),(392,125),(397,122),(397,133),(402,130),(403,141),(407,138),(409,148),(413,146),(417,149),(421,141),(413,133),(404,122),(396,111)]; w=[(x,y+4) for x,y in w]
    ink=c(226,227,224); h=mix(h,ink,np.maximum(poly(w,.15),poly([(856-x,y) for x,y in w],.15))); h=mix(h,c(11,11,13),layer(lambda d_,p:[d_.line(p([(x if s else 856-x,y),(x2 if s else 856-x2,y2)]),fill=255,width=2) for s in(0,1) for x,y,x2,y2 in((391,118,403,126),(396,127,409,135),(402,135,414,142))],.1)*.8)
    h=mix(h,ink,words('DEAN','C:/Windows/Fonts/timesbd.ttf',160,(412,151,444,162),0)); bell=[(418,252),(418,232),(422,212),(428,202),(434,212),(438,232),(438,252)]; h=mix(h,c(96,96,100),poly(rng(bell,-1.0),.2)); h=mix(h,c(17,17,19),poly(bell,.2)); h=mix(h,c(150,150,154),dots([(428,214),(428,246)],1.5))
    hb=one*c(*(back if what!='white' else (12,12,14)))+sheen*.4; [hb:=mix(hb,c(*steel)*v,dots(POSTS,r)) for r,v in((9.5,.6),(8,1),(3,.55))]
    s=Sheet(); s.put(f,FR,FRONT); s.put(b,BK,REAR); s.put(h,HF,FACE1); s.put(hb,HB,FACE2)
    def inlay(d_,fr,w,h_,im):
        for n in(3,5,7,9,12,15,17,19,21): [d_.ellipse(((fr[n]+fr[n-1])/2-r_,h_*y-r_,(fr[n]+fr[n-1])/2+r_,h_*y+r_),fill=(226,226,218)) for r_ in(17 if n<15 else 14,) for y in((.27,.73) if n==12 else (.5,))]
    s.part(BOARD,board(SCALE,END-NUT,22,inlay,wood=(58,33,28),edge=(232,224,196))); s.round(back if what!='white' else (228,227,220),30 if what!='white' else 12)
    def pickup(d_,w,h_,im):
        d_.rectangle((0,0,w,h_),fill=(15,15,17)); d_.rectangle((0,0,w,h_),outline=(50,50,54),width=7); [d_.ellipse((x*w-14,h_/2-14,x*w+14,h_/2+14),fill=(168,168,172)) for x in(.05,.95)]
        for a,col,pin in((.11,(240,224,170),(150,146,132)),(.52,(27,27,30),(196,196,200))): d_.rounded_rectangle((.13*w,a*h_,.87*w,(a+.37)*h_),60,fill=col,outline=tuple(int(v*.6) for v in col),width=5); [d_.ellipse((w*(.5+(i/5-.5)*.58)-14,(a+.185)*h_-14,w*(.5+(i/5-.5)*.58)+14,(a+.185)*h_+14),fill=pin) for i in range(6)]
    s.part(PU,pickup)
    def tom(d_,w,h_,im):
        d_.rectangle((0,0,w,h_),fill=steel); d_.rectangle((0,0,w,h_),outline=tuple(int(v*.55) for v in steel),width=8); d_.rectangle((.13*w,.2*h_,.87*w,.8*h_),fill=(38,38,41) if pale else (12,12,13))
        for i in range(6): x=w*(.5+(i/5-.5)*.60); d_.rectangle((x-w*.042,.24*h_,x+w*.042,.76*h_),fill=tuple(min(255,int(v*1.08)+14) for v in steel))
        [d_.ellipse((x*w-24,h_/2-24,x*w+24,h_/2+24),fill=tuple(int(v*.7) for v in steel)) for x in(.06,.94)]
    s.part(TP,tom); vee=one*c(*steel)*(.90+.12*np.sin((gx*.5+gy)/11))[...,None]; vee=mix(vee,c(26,26,28) if pale else c(90,90,94),dots(HOLES,2.6)); vee=mix(vee,c(120,120,125),dots([(428,980),(372,1021),(484,1021)],2.2)); s.put(vee,VF,BR)
    gold=(206,150,62) if knobs=='gold' else (24,24,27)
    def knob(d_,w,h_,im): d_.rectangle((0,0,w,h_),fill=tuple(int(v*.5) for v in gold)); m=w/2; d_.ellipse((6,6,w-6,h_-6),fill=tuple(int(v*.82) for v in gold)); [d_.line((m+m*.72*np.cos(a),m+m*.72*np.sin(a),m+m*.9*np.cos(a),m+m*.9*np.sin(a)),fill=(60,40,14) if knobs=='gold' else (210,210,206),width=10) for a in np.radians(range(120,440,30))]; d_.ellipse((m*.42,m*.42,w-m*.42,w-m*.42),fill=gold,outline=tuple(int(v*.6) for v in gold),width=9); d_.arc((m*.6,m*.6,w-m*.6,w-m*.6),190,300,fill=tuple(min(255,int(v*1.25)+22) for v in gold),width=16)
    s.part(KN,knob); s.part(KS,lambda d_,w,h_,im:[d_.rectangle((0,0,w,h_),fill=tuple(int(v*.72) for v in gold))]+[d_.line((x,0,x,h_),fill=tuple(int(v*.45) for v in gold),width=5) for x in range(0,w,20)])
    def jack(d_,w,h_,im): d_.rectangle((0,0,w,h_),fill=steel); d_.ellipse((4,4,w-4,h_-4),fill=steel,outline=tuple(int(v*.6) for v in steel),width=7); d_.ellipse((w*.31,h_*.31,w*.69,h_*.69),fill=tuple(int(v*.6) for v in steel)); d_.ellipse((w*.39,h_*.39,w*.61,h_*.61),fill=(8,8,9)); [d_.ellipse((w*(.5+.37*np.cos(a))-9,h_*(.5+.37*np.sin(a))-9,w*(.5+.37*np.cos(a))+9,h_*(.5+.37*np.sin(a))+9),fill=(70,70,74)) for a in(-1.57,.52,2.62)]
    s.part(SW,jack); s.metal(MET,(208,209,214) if pale else (52,52,56)); s.flat(DARK,(18,18,20)); s.flat(CREAM,line); s.flat(BLACK,(12,12,14)); s.flat(SIDE,back); s.metal(PEARL,(206,207,212) if pale else (44,44,48)); s.flat(EXTRA,(236,230,212)); return s.out(size)
if __name__=='__main__': m=model(); print(m.count,'triangles',len(m.f),'uv',m.v['uv'].min(0),m.v['uv'].max(0))
