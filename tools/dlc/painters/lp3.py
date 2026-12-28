"""A Les Paul with three humbuckers: GH2's own Les Paul with its hardware taken off and new put on, and every part painted afresh, larger.
Two of them: bare coils ('coil_...') and metal covers ('cap_...'). python lp3.py counts it"""
from shapes import *; import logos
import gh2,milo,m28
from scipy.ndimage import distance_transform_edt,gaussian_filter,binary_fill_holes
NUT=268; FIT=1.12; ZN=27.95; CX=.185; SCALE=27.95+3.62 # GH2 has it at its own size: guitars.py makes all of them 1.12 larger again
def stock():
    x=milo.parse(gh2.read('char/og/guitars/gen/lespaull.milo_ps2',own=True)); e={n:b for (k,n),b in zip(x.entries,x.bodies)}; return m28.read(e['guitar.mesh']),m28.read(e['guitar_strings.mesh'])
G_,ST_=stock(); V_,F_=G_.verts,G_.faces.astype(int); UV_=V_[:,10:]
px=lambda x:428-(np.asarray(x)-CX)/FIT/S; py=lambda z:NUT-(np.asarray(z)-ZN)/FIT/S # to the plan
AT={'board':(0,0,1,.137),'pickup':(.43,.519,.636,.632),'bridge':(.345,.147,.583,.197),'tail':(.345,.2,.583,.256),'head':(.59,.14,.99,.37),'neck':(.617,.355,.732,.97),'back':(.725,.37,.99,.99),'knob':(.355,.86,.475,.99),'key':(.488,.915,.62,.97),'ring':(.518,.685,.628,.78),'stem':(.518,.78,.628,.985)}
def sort_(): # which part each triangle is of, by where it has its paint
    t=UV_[F_]; got=np.full(len(F_),'front ',dtype='<U6'); free=np.ones(len(F_),bool)
    for n,(a,b,c_,d) in AT.items():
        q=free&((t[...,0]>=a-.002)&(t[...,0]<=c_+.002)&(t[...,1]>=b-.002)&(t[...,1]<=d+.002)).all(1); got[q]=n; free&=~q
    got=np.char.strip(got); got[(got=='key')&(V_[F_][:,:,2].max(1)<20)]='stem'; return got # the switch's tip has its paint beside the keys'
KIND=sort_()
def shape(kind,n=0): # a part's shadow on the plan
    f=F_[KIND==kind]; return layer(lambda d,p:[d.polygon(p([(float(px(V_[i,0])),float(py(V_[i,2]))) for i in t]),fill=255) for t in f],n)
def ends(kind): f=np.unique(F_[KIND==kind]); return [(float(px(V_[i,0])),float(py(V_[i,2]))) for i in f]
FR,BK,HF=fit(ends('front'),FRONT),fit(ends('back'),REAR),fit(ends('head'),FACE1)
def top(x,y): # how high the body's face is at a place of the plan
    X0,Z0=CX+(428-x)*S*FIT,ZN+(NUT-y)*S*FIT; best=0
    for t in F_[KIND=='front']:
        a,b,d=V_[t][:,[0,2]]; m=np.array([b-a,d-a]).T; e=np.linalg.det(m)
        if abs(e)<1e-6: continue
        u,v=np.linalg.solve(m,np.array([X0,Z0])-a)
        if u>=-.01 and v>=-.01 and u+v<=1.01: h=V_[t][:,1]@np.array([1-u-v,u,v]); best=max(best,h)
    return best/FIT
def holes(): # GH2 left the body open under its hardware: the rims of those holes, as rounds of points
    f=F_[KIND=='front']; key=np.unique(np.round(V_[:,:3],2),axis=0,return_inverse=True)[1].reshape(-1); E={}
    for t in f:
        for a,b in((t[0],t[1]),(t[1],t[2]),(t[2],t[0])): E.setdefault(frozenset((key[a],key[b])),[]).append((a,b))
    nxt={}
    for e,l in E.items():
        if len(l)==1: a,b=l[0]; nxt.setdefault(key[a],[]).append((key[b],a))
    out=[]
    while any(nxt.values()):
        at=next(k for k,v in nxt.items() if v); round_=[]
        while nxt.get(at): at,i=nxt[at].pop(); round_.append(i)
        out.append(round_)
    out.sort(key=lambda q:-np.ptp(V_[q][:,2])); return [q for q in out[1:] if len(q)>2 and np.ptp(V_[q][:,0])>1.5]
STRINGS=ST_.verts[:,:3]@ST_.local[:9].reshape(3,3)+ST_.local[9:]
def ends_of_strings(): # where the six cross the bridge and the nut, thickest first, on the plan
    b=STRINGS[np.abs(STRINGS[:,2]+3.9)<.2]; n=STRINGS[(STRINGS[:,2]>28.5)&(STRINGS[:,2]<30)]; return (px(b[:,0].max()),px(b[:,0].min()),b[:,1].max()/FIT),(px(n[:,0].max()),px(n[:,0].min()),n[:,1].max()/FIT)
B_,N_=ends_of_strings(); SADDLE,TAIL=float(py(-3.62)),float(py(-5.85)); MIDS=[float(py(z)) for z in(3.02,.62,-1.78)]
cx=lambda y:(N_[0]+N_[1])/2+((B_[0]+B_[1])/2-(N_[0]+N_[1])/2)*(y-NUT)/(SADDLE-NUT) # the strings' middle: the neck is set a hair askew
# finishes: name, about, burst (middle, between, edge) or plain colour, figure, flakes, back, plating, knobs, plastic
FINISH={
 'coil_cherry':('Cherry Sunburst',"Amber in the middle, fire at the edges. Seventies arenas asked for it by name.",((236,164,44),(226,84,22),(186,22,20)),.10,0,(150,26,20),'chrome','gold','cream'),
 'coil_flame':('Flamed Cherry Burst','Tiger stripes under a cherry fade.',((240,158,34),(222,92,20),(166,24,18)),.55,0,(134,22,18),'chrome','gold','cream'),
 'coil_tobacco':('Tobacco Sunburst','Honey, then brown, then smoke-dark at the rim.',((222,140,46),(136,66,22),(30,17,12)),.12,0,(74,30,18),'chrome','gold','cream'),
 'coil_blue':('Blue Sparkle Burst','Silver flake drifting into deep space blue.',((206,204,196),(120,166,190),(12,84,160)),0,1,None,'chrome','clear','cream'),
 'coil_ebony':('Ebony','Plain black, three cream pickups. No further questions.',((13,12,13),)*3,0,0,(13,12,13),'chrome','gold','cream'),
 'cap_ebony':('Black Beauty','A tuxedo with gold cufflinks.',((13,12,13),)*3,0,0,(13,12,13),'gold','black','black'),
 'cap_lemon':('Lemon Burst','Sun-faded to yellow, the way the good ones go.',((240,196,72),(232,168,58),(180,92,34)),.42,0,(128,42,26),'chrome','gold','cream'),
 'cap_wine':('Wine Red','A dark red, best served loud.',((104,10,20),(98,9,18),(80,7,14)),.05,0,(88,9,16),'gold','gold','cream'),
 'cap_tobacco':('Tobacco Sunburst','Honey, then brown, then smoke-dark at the rim.',((222,140,46),(136,66,22),(30,17,12)),.12,0,(74,30,18),'chrome','black','black'),
 'cap_blue':('Blue Sparkle Burst','Silver flake drifting into deep space blue.',((206,204,196),(120,166,190),(12,84,160)),0,1,None,'gold','clear','black'),
 'cap_cherry':('Cherry Sunburst','Amber in the middle, fire at the edges, chrome on top.',((236,164,44),(226,84,22),(186,22,20)),.10,0,(150,26,20),'chrome','gold','cream'),
 'two_woden':('Woden God','Buzzsaw stripes over burl maple. It bites.',((230,142,80),(216,122,62),(16,12,11)),0,0,(13,12,13),'black','black','black')}
SAW=[[(0,0,4),(-7,-28,7),(-10,-50,10),(-17,-78,13),(-30,-98,15),(-52,-108,17),(-57,-125,14),(-56,-150,14),(-50,-185,18)],[(0,0,4),(12,-28,6),(14,-50,8),(14,-78,11),(8,-110,12),(0,-150,12)],[(0,0,4),(24,-28,7),(34,-50,10),(41,-70,12),(47,-92,11),(46,-115,14),(38,-140,20)],[(0,0,4),(38,-27,6),(52,-42,9),(63,-58,11),(70,-78,14),(72,-100,16),(66,-120,20),(70,-140,30)],
 [(0,0,4),(45,-20,7),(62,-30,9),(78,-43,14),(92,-62,22),(110,-85,30)],[(0,0,4),(45,-9,6),(65,-13,8),(82,-20,11),(100,-32,18)],[(0,2,4),(45,7,6),(70,6,7),(90,3,10),(112,-6,18),(135,-20,30)],[(0,4,4),(45,21,6),(65,27,8),(90,30,9),(110,29,10),(135,22,18),(160,10,30)],[(0,6,5),(42,43,8),(58,54,9),(75,61,11),(95,65,13),(115,64,16),(135,58,18),(175,60,40)],
 [(0,8,5),(22,47,10),(38,68,13),(55,84,15),(75,93,16),(95,97,17),(108,98,16),(116,110,15),(124,130,16),(130,160,18),(133,190,24)],[(0,8,5),(7,52,11),(14,75,14),(28,98,19),(42,114,20),(58,124,19),(68,128,16),(69,145,17),(69,170,20),(68,200,26)],[(0,8,5),(-7,55,9),(-12,80,14),(-10,105,18),(0,125,19),(14,138,18),(15,155,18),(9,175,22),(0,205,28)],
 [(0,8,4),(-22,48,9),(-38,70,11),(-46,92,13),(-45,112,15),(-36,135,18),(-37,142,20),(-50,165,20),(-75,195,26)],[(0,6,4),(-38,36,9),(-58,55,12),(-72,75,13),(-79,98,13),(-77,120,16),(-95,130,16),(-115,135,18),(-140,140,30)],[(0,4,4),(-43,17,8),(-65,30,10),(-85,47,11),(-98,65,13),(-106,84,14),(-125,89,17),(-150,92,26)],[(0,2,4),(-45,1,6),(-70,5,7),(-90,11,9),(-108,22,18),(-130,45,30)],
 [(0,0,4),(-45,-16,8),(-65,-14,8),(-85,-10,9),(-110,-5,16)],[(0,0,4),(-30,-26,7),(-45,-34,9),(-60,-41,10),(-80,-45,12),(-105,-40,24)],[(0,0,4),(-17,-28,7),(-28,-45,11),(-42,-62,13),(-58,-73,14),(-78,-80,16),(-105,-80,30)]] # its teeth as they lie on the listing's photo: from the bridge pickup's middle, with their widths
def model(what='coil_cherry'):
    bare=what.startswith('coil'); M=Mesh(); C={}; mark=lambda n:C.__setitem__(n,len(M.f)-sum(C.values()))
    P=np.c_[(V_[:,0]-CX)/FIT,V_[:,1]/FIT,14.85+(V_[:,2]-ZN)/FIT]; done_={}
    def place(kind,i):
        (a,b,c_,d),(u,v)=AT.get(kind,(0,0,1,1)),UV_[i]; q=lambda B,e=1:(B[0]+e+(u-a)/(c_-a)*(B[2]-B[0]-2*e),B[1]+e+(v-b)/(d-b)*(B[3]-B[1]-2*e))
        x,y=float(px(V_[i,0])),float(py(V_[i,2])); on=lambda g:(g[0]+x*g[2],g[1]+y*g[2])
        if kind=='front': return on(FR)
        if kind=='back': return on(BK)
        if kind=='head': return on(HF)
        if kind=='board': return BOARD[0]+1+(ZN-V_[i,2])/23.82*(BOARD[2]-2),BOARD[1]+1+min(max((v-.032)/.098,0),1)*(BOARD[3]-BOARD[1]-2)
        if kind=='neck': return BACK[0]+2+min(max((v-.359)/.603,0),1)*(BACK[2]-BACK[0]-4),BACK[1]+2+(u-.631)/.099*(BACK[3]-BACK[1]-4)
        if kind=='knob': return KN[0]+20+(u-.4155)/.0565*19,KN[1]+20+(v-.925)/.060*19
        if kind=='key': return q(PEARL,4)
        if kind=='ring': return SW[0]+15+(u-.573)/.051*14,SW[1]+15+(v-.732)/.043*14
        return mid(CREAM)
    for t,kind in zip(F_,KIND):
        if kind in('pickup','bridge','tail'): continue
        r=[]
        for i in t:
            if (kind,i) not in done_: done_[kind,i]=M.v(tuple(P[i]),tuple(V_[i,3:6]),place(kind,i))
            r.append(done_[kind,i])
        M.tri(*r)
    for q in holes(): # filled in
        P2=[(float(px(V_[i,0])),float(py(V_[i,2]))) for i in q]; a=[M.v(tuple(P[i]),(0,1,0),(FR[0]+x*FR[2],FR[1]+y*FR[2])) for i,(x,y) in zip(q,P2)]; [M.tri(*(a[k] for k in t)) for t in ears(P2)]
    for kind,lo,hi in(('pickup',0,9),('pickup',-9,0),('bridge',-9,9),('tail',-9,9)): # and the feet of the old hardware covered
        v=V_[np.unique(F_[KIND==kind])]; v=v[(v[:,2]>lo)&(v[:,2]<hi)]; q=[v[np.argmax(v[:,[0,2]]@np.array(d))] for d in((1,1),(1,-1),(-1,-1),(-1,1))]; g=lambda k:(float(px(k[0])),float(py(k[2]))); low=v[:,1].min()/FIT
        M.quad(*[M.v((X(x),min(k[1]/FIT,top(x+(6 if x<428 else -6),y)+.03),Z(y)),(0,1,0),(FR[0]+x*FR[2],FR[1]+y*FR[2])) for k in q for x,y in[g(k)]])
    hd=np.unique(F_[KIND=='head']); H3=V_[hd]; H3=H3[(H3[:,4]>.9)&(py(H3[:,2])<py(H3[:,2]).min()+70)]; A=np.c_[px(H3[:,0]),py(H3[:,2]),np.ones(len(H3))]; pl,*_=np.linalg.lstsq(A,H3[:,1]/FIT,rcond=None); off=(H3[:,1]/FIT-A@pl); E=np.array(ends('head')); y0=E[:,1].min(); assert np.ptp(off)<.1; n=np.array([pl[0]/S,1,pl[1]/S]); n/=np.linalg.norm(n)
    from scipy.spatial import ConvexHull; ring=E[ConvexHull(E).vertices]; logos.sheet_(M,(E[:,0].mean(),y0+21),(1,0),54,lambda x,y:float(pl@(x,y,1))+max(0,off.max())+.03,logos.AT_GIBSON,inset([tuple(p) for p in ring],2.5)[0],n)
    mark("GH2's own")
    for y in MIDS[::2] if what[:3]=='two' else MIDS: # a ring, and in it two bobbins side by side or one cover
        m=cx(y); h=max(top(m,y+20),top(m,y-20),top(m,y)); lo=min(top(m-40,y),top(m+40,y))-.12; box(M,m-43,y-21.2,m+43,y+21.2,lo,h+.10,EXTRA,taper=.03,side=CREAM); w=35.5
        if bare: box(M,m-w,y-16.4,m+w,y+16.4,h+.06,h+.26,PU,taper=.05,side=SIDE)
        else: box(M,m-w,y-16.4,m+w,y+16.4,h+.06,h+.27,PU,taper=.07,side=MET)
    mark('pickups'); m=cx(SADDLE); h=top(m,SADDLE); box(M,m-42,SADDLE-9.5,m+42,SADDLE+9.5,h+.02,B_[2]-.02,BR,taper=.05,side=MET); m=cx(TAIL); h=top(m,TAIL); box(M,m-46,TAIL-9.5,m+46,TAIL+9.5,h+.05,max(h+.34,B_[2]-.18),TP,taper=.07,side=MET); mark('bridge and tail'); return done(M,C)
def strings(): # GH2's own run past the nut to the posts; ours keep to its places
    L=[]; h=max(top(cx(TAIL),TAIL)+.36,B_[2]-.16); ends_=posts()
    for i in range(6):
        w=.045-.005*i; f=i/5; n=(X(N_[0]+(N_[1]-N_[0])*f),N_[2]+.03,Z(NUT)); b=(X(B_[0]+(B_[1]-B_[0])*f),B_[2]+.02,Z(SADDLE)); t=(X(B_[0]+(B_[1]-B_[0])*f),h,Z(TAIL)); L+=[(n,b,w),(b,t,w),(n,(X(ends_[i][0]),ends_[i][2],Z(ends_[i][1])),w)]
    return L
def posts(): # beside each tuner's key, thickest string first
    hd=V_[np.unique(F_[KIND=='head'])]; out=[]
    for a,z in((1.12,29.6),(1.08,31.35),(1.04,32.95),(-.74,32.9),(-.78,31.3),(-.82,29.3)): j=np.argsort(np.abs(hd[:,2]-z))[:8]; out.append((float(px(a)),float(py(z)),hd[j,1].max()/FIT+.12))
    return out
def paint(what='coil_cherry',size=512):
    bare=what.startswith('coil'); two=what[:3]=='two'; name,_,burst,figure,flakes,rear,plating,knobs,plastic=FINISH[what]; gold=plating=='gold'; gx,gy=grid(); H,W=gx.shape; one=np.ones((H,W,3),'f4'); n1,n2=rough(1,(9,.6),(24,.4)),rough(2,(40,.5),(120,.5))
    METAL=(226,184,96) if gold else (44,44,48) if plating=='black' else (214,216,221); IV=c(238,230,206); u=gx*.55+gy*.35; sheen=np.exp(-((u-590+12*n1)/20)**2)
    def wood(m,B,fig,flake,seed): # a colour by how far from the edge, over figured maple or metal flake
        d=distance_transform_edt(m>.5)/K; d=gaussian_filter(np.minimum(d,95),12*K*.6)*.75+np.minimum(d,95)*.25; t=np.clip((d-10)/58,0,1); a,b,e=(c(*v) for v in B); s=lambda q:q*q*(3-2*q); p=s(np.clip(t*2,0,1)); q=s(np.clip(t*2-1,0,1)); img=mix(mix(one*e,one*b,p),one*a,q)
        r=np.random.default_rng(seed); stripe=np.sin((gy+2.2*n1+.16*np.abs(gx-428))/2.3+1.5*n2)*.5+.5; img=img*(1-fig*.60*(1-stripe)*(.75+.25*n1))[...,None]*(1+.05*np.sin(gx*1.1+1.5*n1))[...,None] if fig else img
        if flake: g=r.random((H//4+1,W//4+1)); g=np.kron(g,np.ones((4,4)))[:H,:W]; img=img*(.80+.34*g)[...,None]; img=np.where((g>.965)[...,None],img*.35+.72,img)
        return img
    body=binary_fill_holes(np.maximum(shape('front',.0),shape('back',.0))>.5).astype('f4'); top_=wood(body,burst,figure,flakes,3)+(sheen*.05)[...,None]
    dd=distance_transform_edt(body>.5)/K
    if two: # burl, with its knots; black teeth out of a hub behind the bridge's pickup; black again by the edge
        r=np.random.default_rng(11); knots=[(r.uniform(290,570),r.uniform(760,1120)) for _ in range(26)]+[(428+86,MIDS[2]+130),(428-72,MIDS[2]+138),(428+55,MIDS[2]+148)]; near=sum(np.exp(-((gx-x)**2+(gy-y)**2)/q) for (x,y),q in zip(knots,r.uniform(20,90,29))); burl=one*c(222,134,72)*(1+.05*n1+.05*n2+.05*np.sin(gx/9+2.4*n1+gy/17))[...,None]; burl=mix(burl,c(146,66,28),np.clip(near*(.45+.35*n2+.25*n1),0,.8))
        x0,y0=cx(MIDS[2]),MIDS[2]; saw=layer(lambda d,p:[(d.polygon(p([(a[0]+x0+nx*a[2]/2,a[1]+y0+ny*a[2]/2),(b[0]+x0+nx*b[2]/2,b[1]+y0+ny*b[2]/2),(b[0]+x0-nx*b[2]/2,b[1]+y0-ny*b[2]/2),(a[0]+x0-nx*a[2]/2,a[1]+y0-ny*a[2]/2)]),fill=255),d.ellipse(p([(b[0]+x0-b[2]/2.15,b[1]+y0-b[2]/2.15),(b[0]+x0+b[2]/2.15,b[1]+y0+b[2]/2.15)]),fill=255)) for T_ in SAW for a,b in zip(T_,T_[1:]) for m in[np.hypot(b[0]-a[0],b[1]-a[1])] for nx,ny in[((a[1]-b[1])/m,(b[0]-a[0])/m)]],.3)
        q=np.clip((gaussian_filter(np.minimum(dd,70),6)-15)/27,0,1); q=q*q*(3-2*q); top_=mix(one*c(14,12,12),mix(burl,c(15,13,13),saw),q)+(sheen*.05)[...,None]
    f=mix(one*IV,one*c(20,18,18),np.clip((dd-5.0)*2,0,1)); f=mix(f,top_,np.clip((dd-6.0)*2,0,1)); f=np.where((body>.5)[...,None],f,IV)
    tri=F_[((F_>=710)&(F_<=726)).all(1)] # GH2's pickguard
    guard=layer(lambda d,p:[d.polygon(p([(float(px(V_[i,0])),float(py(V_[i,2]))) for i in t]),fill=255) for t in tri],.25) if len(tri) else np.zeros((H,W),'f4'); PL=c(238,226,196) if plastic=='cream' else c(18,18,20); f=mix(f,PL,np.clip((guard-.5)*4+.5,0,1)) if not two else f
    sh=layer(lambda d,p:[d.rectangle(p([(cx(y)-w-1,y-a),(cx(y)+w+3,y+a+3)]),fill=255) for y,w,a in[(y,43,21) for y in (MIDS[::2] if two else MIDS)]+[(SADDLE,42,10),(TAIL,46,10)]],2.2); f=mix(f,c(6,5,5),sh*.55)
    rb=binary_fill_holes(shape('back',0)>.5).astype('f4'); back=(wood(rb,burst,0,1,8) if flakes else one*c(*rear)*(1+.05*np.sin(gx*.9+2*n1)+.04*n2)[...,None])+(sheen*.05)[...,None]; back=np.where((rb>.5)[...,None],back,back[int((SADDLE-OY)*K),int((428-OX)*K)] if not flakes else c(*burst[2])*.9)
    if two: # the neck's end is of the back's part: brown, as the neck is
        wide=(rb>.5).sum(1)/K; y0=OY+int(np.argmax(wide>66))/K; back=mix(back,c(112,46,24)*(1+.25*np.exp(-((gx-cx(y0)+6)/7)**2))[...,None],np.clip((y0-gy)*2,0,1))
    px0=np.array(ends('back')); x1=px0[:,0].max(); lowy=SADDLE+60; plate_=[(428+70,lowy-28),(428+104,lowy-26),(428+112,lowy+4),(428+92,lowy+34),(428+62,lowy+24)]; back=mix(back,c(12,12,13),poly(plate_)); back=mix(back,c(190,190,194),dots(inset(plate_,5)[0],1.9)); sw=[(428-88,float(py(5.3)))]; back=mix(back,c(12,12,13),dots(sw,19)); back=mix(back,c(190,190,194),dots([(sw[0][0]+13*np.cos(a),sw[0][1]+13*np.sin(a)) for a in(.5,2.6,4.7)],1.9))
    # headstock: black, bound, the split diamond, the name in pearl and a bell for the rod's cover
    hm=shape('head',0); hd=distance_transform_edt(hm>.5)/K; h=mix(one*IV,one*c(11,11,13),np.clip((hd-1.5)*2,0,1)); h=np.where((hm>.5)[...,None],h,IV); E=ends('head'); ey0,ey1=min(y for _,y in E),max(y for _,y in E); m=np.mean([x for x,_ in E]); L_=ey1-ey0; pearl=one*c(196,202,202)*(1+.06*np.sin(gx/3+gy/4))[...,None]
    dy=ey0+L_*.47; dia=[(m,dy-34),(m+16,dy),(m,dy+34),(m-16,dy)]; split=np.clip(layer(lambda d,p:(d.line(p([(m,dy-40),(m,dy+40)]),fill=255,width=int(3*K)),[d.line(p([(m-20,dy+s*5-3),(m+20,dy+s*5+3)]),fill=255,width=int(2.2*K)) for s in(1,-1)]),.2),0,1); h=mix(h,pearl,poly(dia,.15)*(1-split))
    by=ey1-7; bell=[(m-15,by),(m-14,by-16),(m-11,by-27),(m-5,by-34),(m,by-41),(m+5,by-34),(m+11,by-27),(m+14,by-16),(m+15,by)]; h=mix(h,c(214,212,204),poly(rng(bell,-1.4),.15)); h=mix(h,c(214,168,66) if two else c(20,20,22),poly(bell,.15)); h=mix(h,c(200,200,204),dots([(m,by-34),(m,by-5)],1.5)); ps_=[(x,y) for x,y,_ in posts()]
    for r,v in((7.0,.36),(5.8,.80),(2.7,.4),(1.9,.75)): h=mix(h,c(*METAL)*v,dots(ps_,r))
    s=Sheet(); logos.gibson(s,(212,218,220),(11,11,13)); s.put(f,FR,FRONT); s.put(back,BK,REAR); s.put(h,HF,FACE1)
    r=np.random.default_rng(6); ab=lambda w,h_:Image.fromarray((np.clip(.90+.07*np.sin(np.mgrid[0:h_,0:w][0]/23+np.mgrid[0:h_,0:w][1]/31)+.05*np.sin(np.mgrid[0:h_,0:w][1]/9),0,1)[...,None]*np.array([232,238,240])).astype('u1'))
    def inlay(d,fr,w,h_,im):
        for n in(1,3,5,7,9,12,15,17,19,21):
            if n>=len(fr): continue
            a,b=fr[n-1],fr[n]; g=(b-a)*.24; im.paste(ab(int(b-a-2*g),int(h_*.62)),(int(a+g),int(h_*.19)))
    s.part(BOARD,board(SCALE,23.82,22,inlay,wood=(27,22,21),edge=(238,230,206))); s.round((112,46,24) if two else tuple(int(v) for v in(rear or tuple(.85*v for v in burst[2]))),46)
    ring=(236,226,198) if plastic=='cream' else (19,19,21); s.part(EXTRA,lambda d,w,h_,im:(d.rectangle((0,0,w,h_),fill=ring),d.rectangle((0,0,w,h_),outline=tuple(int(v*.78) for v in ring),width=7),[d.ellipse((x*w-10,h_*.5-14,x*w+10,h_*.5+14),fill=(96,96,100)) for x in(.045,.955)]))
    def pickup(d,w,h_,im):
        if two: d.rectangle((0,0,w,h_),fill=(30,28,27)); d.rectangle((0,0,w,h_),outline=(58,56,55),width=9); d.text((w*.5,h_*.5),'EMG',font=ImageFont.truetype('C:/Windows/Fonts/ariblk.ttf',70),fill=(84,82,80),anchor='mm')
        elif bare:
            d.rectangle((0,0,w,h_),fill=(24,22,22))
            for y0,y1 in((.03,.485),(.515,.97)):
                d.rounded_rectangle((.012*w,y0*h_,.988*w,y1*h_),60,fill=(240,229,194),outline=(178,164,126),width=7)
                for i in range(6): x,y=w*(.5+(i/5-.5)*.70),(y0+y1)/2*h_; d.ellipse((x-30,y-30,x+30,y+30),fill=(62,62,66)); d.ellipse((x-23,y-23,x+23,y+23),fill=(30,30,33)); d.ellipse((x-11,y-13,x+9,y+7),fill=(120,120,126))
        else:
            yy,xx=np.mgrid[0:h_,0:w]; g=.74+.20*np.sin(yy/h_*5.2+.5)+.10*np.cos(xx/w*7+yy/h_*2); im.paste(Image.fromarray((np.clip(g,0,1.12)[...,None]*np.array(METAL)).clip(0,255).astype('u1'))); d.rectangle((0,0,w,h_),outline=tuple(int(v*.5) for v in METAL),width=9)
            for i in range(6): x,y=w*(.5+(i/5-.5)*.70),h_*.29; d.ellipse((x-27,y-27,x+27,y+27),fill=tuple(int(v*.42) for v in METAL)); d.ellipse((x-22,y-22,x+22,y+22),fill=tuple(int(v*.92) for v in METAL)); d.line((x-15,y+7,x+15,y-7),fill=(44,40,34),width=8)
    s.part(PU,pickup)
    def bridge(d,w,h_,im):
        [d.line((0,y,w,y),fill=tuple(int(v*(.62+.36*np.sin(y/h_*np.pi))) for v in METAL)) for y in range(h_)]; d.rectangle((.15*w,.16*h_,.85*w,.84*h_),fill=(38,36,36))
        for i in range(6): x=w*(.5+(i/5-.5)*.60); d.rectangle((x-36,.18*h_,x+36,.82*h_),fill=(150,150,156) if two else METAL,outline=(30,28,28),width=5); d.line((x,.18*h_,x,.82*h_),fill=(52,48,46),width=8); d.line((x-30,.5*h_,x+30,.5*h_),fill=tuple(int(v*.6) for v in METAL),width=8)
        for x in(.07,.93): d.ellipse((x*w-52,h_/2-52,x*w+52,h_/2+52),fill=METAL,outline=(80,74,66),width=8); d.line((x*w-30,h_/2+10,x*w+30,h_/2-10),fill=(50,46,42),width=12)
    s.part(BR,bridge)
    def tail(d,w,h_,im):
        [d.line((0,y,w,y),fill=tuple(int(min(255,v*(.60+.46*np.sin((y/h_)**.8*np.pi)))) for v in METAL)) for y in range(h_)]
        for x in(.065,.935): d.ellipse((x*w-56,h_/2-56,x*w+56,h_/2+56),fill=METAL,outline=(84,78,70),width=9); d.line((x*w-36,h_/2,x*w+36,h_/2),fill=(56,50,46),width=13)
    s.part(TP,tail); KC={'gold':((206,150,52),(244,206,112),(120,78,22)),'black':((22,22,24),(74,74,80),(8,8,9)),'clear':((206,208,212),(246,246,248),(120,124,130))}[knobs]
    def knob(d,w,h_,im):
        d.rectangle((0,0,w,h_),fill=KC[0]); m=w/2; e=lambda r,**k:d.ellipse((m-r*m,m-r*m,m+r*m,m+r*m),**k); e(.98,fill=KC[2]); e(.90,fill=KC[0])
        for i in range(24): a=i*np.pi/12; d.line((m+.72*m*np.cos(a),m+.72*m*np.sin(a),m+.88*m*np.cos(a),m+.88*m*np.sin(a)),fill=KC[1],width=5)
        e(.62,fill=KC[2]); e(.57,fill=KC[0]); e(.40,outline=KC[1],width=6); d.arc((m*.3,m*.3,w-m*.3,w-m*.3),200,290,fill=KC[1],width=9)
    s.part(KN,knob)
    s.part(SW,lambda d,w,h_,im:(d.rectangle((0,0,w,h_),fill=ring),d.ellipse((4,4,w-4,h_-4),fill=ring,outline=tuple(int(v*.72) if plastic=='cream' else 60 for v in ring),width=6),d.ellipse((w*.31,h_*.31,w*.69,h_*.69),fill=METAL,outline=(80,76,70),width=6)))
    s.metal(MET,METAL); s.flat(DARK,(20,20,22)); s.flat(CREAM,ring); s.flat(SIDE,(206,190,150)); s.metal(PEARL,(206,166,84) if gold else (48,48,52) if two else (186,188,194)); return s.out(size)
if __name__=='__main__': m=model(); print(m.count,'triangles',len(m.f),'uv',m.v['uv'].min(0),m.v['uv'].max(0),'posts',np.round(posts(),2).tolist(),'mids',MIDS,SADDLE,B_,N_)
