"""A striped, taped and battered Strat: the HSS body with its middle pickup, one knob and the switch taken out"""
import strats2; from strats2 import *
K=60
WF=[(-16.6,6.4,-14.9,4.0,1.0),(-18.3,-.95,-11.2,5.5,.5),(-14.3,3.4,-12.2,1.5,.9),(-13.3,3.55,-9,4.45,.35),(-12.0,5.3,-11.3,1.9,.35),(-11.1,2.55,-9.5,2.15,-8,2.02,-7,2.1,-3.8,2.55,.25),(-10.2,3.62,-9,3.4,-7.5,3.5,-6.2,4.0,.2),(-10,3.0,-8.8,3.05,-7.6,3.12,-6.4,2.9,.16),(-8.5,4.6,-8.4,3.3,.2),(-8.45,3.0,-8.8,2.3,.18),(-7.85,4.6,-7.3,2.0,.28),(-7.3,2.1,-5.2,3.05,.22),(-5.2,3.4,-5.5,1.0,.5),(-6.2,5.1,-3.4,3.2,.5),(-4.95,5.8,-4.55,4.1,.4),(-2.9,6,-2.7,3.5,.5),(-9,1.1,-7.3,2.05,.25),(-8.2,1.7,-8.1,.45,.25),(-8.95,-1.5,-8.1,-.8,-8.15,.1,.24),(-19.4,-3.2,-17.0,-3.1,.5),(-16.95,-2.9,-17.45,-5.8,.35),(-9.35,-2.0,-8.7,-3.1,.28),(-9.2,-2.15,-6.6,-2.35,.24),(-10.2,-3.25,-7.8,-2.5,.5),(-8.1,-3.45,-3.3,-4.8,.5),(-6.75,-3.2,-6.3,-5.5,.32),(-6.1,-5.4,-5.2,-4.4,.32),(-9.4,-3.95,-6.0,-5.2,.2),(-18.5,4.3,-17.5,3.1,.28),(-19.4,1.8,-18.6,1.1,-17.6,.7,.28),(-18.4,3.5,-18.3,2.5,.4),(-13.2,2.2,-13.1,-.1,.35),(-10.9,2.1,-10.5,1.2,.4)]
PF=[[(-18.5,-1),(-16.45,-1),(-16.2,.05),(-17.4,-.35),(-16.3,1.0),(-16.6,1.0)],[(-14.9,-1.85),(-13.8,-1.95),(-13.95,-3.1),(-15.2,-4.6),(-16.1,-5.5),(-17.1,-5.0),(-16.9,-3.2)]]
BF=[(-19.5,-1.05,-11.5,5.9,1.05),(-14.2,6.5,-15.7,2.8,.7),(-18.1,4.35,-15.7,2.25,.28),(-18.3,2.55,-17.1,1.5,.42),(-19.5,-1.4,-16,-1.3,-13,-1.6,-5.7,-2.45,.52),(-16.45,-1.1,-16.95,-3.5,.36),(-17.4,-5.4,-15,-6.0,.6),(-10.1,-4.0,-6.2,-3.05,.5),(-6.7,-2,-6.6,-3.3,.35),(-6.8,5.1,-3.8,3.1,.38),(-5.1,4,-4.9,3.0,.36),(-4.4,5.8,-3.0,3.6,.55),(-1.5,5.7,-1.5,3.8,.5),(-9.9,5.1,-10.75,3.5,.3),(-11.5,4.8,-12.05,3.7,.27),(-5.6,-3.95,-4.9,-4.6,.38),(-4.45,-4.75,-3.6,-4.75,.32)]
WB=[(-2,5.7,-2,3.6,.5),(-3.5,5.6,-3.95,3.0,.42),(-6.6,4.95,-4.8,4.05,.4),(-9.6,4.8,-9.2,3.2,.24),(-8.2,4.3,-9.6,2.8,.32),(-11.05,5.3,-11.0,3.3,.2),(-14.4,6.4,-15.3,4.1,.2),(-16.85,6.6,-16.85,4.9,.85),(-15.2,4.3,-16.5,5.1,.6),(-16.7,4.3,-19.3,3.9,.9),(-17,4.4,-17.2,-1.0,.9),(-17,-.85,-19.5,-.5,.42),(-6,.75,-8.2,1.15,.22),(-6,.35,-8.6,.42,.26),(-6,-.12,-9.1,-.45,.22),(-6,-.5,-10,-1.55,.22),(-6.7,-1.85,-12,-1.2,.22),(-6.6,-2.9,-10.3,-2.55,.18),(-5.6,-2.7,-9.1,-4.35,.48),(-7.9,-2.9,-7.1,-5.3,.3),(-5.1,-3.5,-6.0,-5.6,.32),(-13.4,-2.3,-13.2,-6,.55),(-13.4,-5.05,-15.8,-4.05,.5),(-14.3,-2.2,-15.7,-4.3,.3),(-16,-3.3,-17.6,-5.8,.85),(-16.9,-1.8,-19.2,-3.1,.8)]
BB=[(-2.95,5.8,-3.25,3.4,.5),(-4.7,5.6,-4.2,2.5,.46),(-7.6,4.6,-9.3,2.5,.42),(-11.65,5.7,-11.4,3.3,.75),(-13.9,6.4,-15.95,1.75,.46),(-15.3,4.0,-18.7,5.4,.6),(-8.85,2.0,-8.2,-1.1,.27),(-6.6,-2.4,-13.5,-1.7,-19.5,-1.15,.75),(-16.7,-.9,-18.1,-4.1,.6),(-13.8,-2.2,-17.1,-5.6,.5),(-9.8,2.2,-13.8,1.9,.75),(-8,1.05,-10,.9,.2)]
WOODB=[(-5.9,3.4,-7.3,2.5,-9,2.25,-11,3.1,-13.4,4.45,.34)]; WOODBP=[[(-11.0,2.8),(-11.9,3.7),(-12.4,3.2),(-13.6,2.5),(-13.0,1.9),(-12,1.3)]]
def sheet(strokes,polys=()):
    im=Image.new('L',(21*K,16*K)); d=ImageDraw.Draw(im); p=lambda z,x:((z+20.5)*K,(8-x)*K)
    for *c,w in strokes:
        c=[p(*c[i:i+2]) for i in range(0,len(c),2)]; d.line(c,fill=255,width=int(w*K),joint='curve')
    for c in polys: d.polygon([p(*v) for v in c],fill=255)
    return np.asarray(im.filter(ImageFilter.GaussianBlur(2))).astype('f4')/255
def model():
    q=customs.model('stratocaster02'); drop=[]
    for g in parts(q):
        w=np.unique(q.f[g]); lo,hi=q.v['p'][w].min(0),q.v['p'][w].max(0); near=lambda x0,x1,z0,z1:lo[0]>x0 and hi[0]<x1 and lo[2]>z0 and hi[2]<z1 and lo[1]>0
        if near(-1.5,1.6,-10.4,-9.3) or near(-5.5,-4.2,-14.7,-13.3) or near(-4.3,-3.6,-11.9,-11.1): drop+=list(g)
    f=np.delete(q.f,drop,0); use,inv=np.unique(f,return_inverse=True); return NS(v=q.v[use],f=inv.reshape(-1,3).astype(q.f.dtype),local=q.local)
def paint(which='frank'):
    full,o=strats2.paint('rallye_hss',(224,172,104)); q=model(); a2,g2,k2=source('stratocaster02'); a1,_,_=source('stratocaster01'); body,neck,hw=classes(full); P=parts(full); s=N/1024
    box=lambda x0,y0,x1,y1:(lambda z:(z.__setitem__((slice(int(y0*s),int(y1*s)),slice(int(x0*s),int(x1*s))),True),z)[1])(np.zeros((N,N),bool))
    M=places(full,P[0]); x,z,face=np.nan_to_num(M[...,0]),np.nan_to_num(M[...,1]),np.nan_to_num(M[...,2]); known=np.isfinite(M[...,0]); back=face<-.35; front=face>.35; B=(grow(body,3)&~grow(neck,1)&~(hw&~body))|(body&~neck)
    r1,r2=noise(41,(150,.6),(400,.5)),noise(42,(150,.6),(400,.5)); X,Z=x+.035*r1,z+.035*r2
    at=lambda S:S[np.clip(((8-X)*K).astype(int),0,S.shape[0]-1),np.clip(((Z+20.5)*K).astype(int),0,S.shape[1]-1)]
    both=lambda f,b:np.where(back,at(b),at(f))[...,None]
    n=noise(43,(24,.5),(70,.5),(180,.4)); fine=noise(44,(120,.5),(300,.6))[...,None]
    red=rgb(196,10,26)*(1+.03*fine); white=rgb(236,230,222)*(1+.02*fine); black=rgb(22,20,22)*(1+.08*fine); wood=rgb(206,160,110)*(1+.09*fine)
    w,k=both(sheet(WF,PF),sheet(WB)),both(sheet(BF),sheet(BB)); c=red*(1-w)+white*w; torn=np.clip((noise(45,(60,.7),(200,.6))-1.45)/.2,0,1)[...,None]; k=k*(1-torn); c=c*(1-k)+black*k
    # chips: along the edges, down to black, white and wood
    e=blur(front.astype('f4'),3.2); e2=blur(back.astype('f4'),3.2); rim=np.clip(4*e*(1-e),0,1)*known+np.clip(4*e2*(1-e2),0,1)*known; chip=rim*.95+n*.62
    ch=np.clip((chip-1.02)/.12,0,1)[...,None]; c=c*(1-ch)+black*ch; ch=np.clip((chip-1.22)/.12,0,1)[...,None]; c=c*(1-ch)+wood*ch
    wb=(at(sheet(WOODB,WOODBP))*back)[...,None]; halo=(at(sheet([(*v[:-1],v[-1]+.16) for v in WOODB],[[(a+(-.12 if a<-12.2 else .12),b*1.04) for a,b in p] for p in WOODBP]))*back)[...,None]; c=c*(1-halo*.8)+rgb(60,40,30)*halo*.8; c=c*(1-wb)+wood*wb
    wf=np.zeros_like(wb)
    for cz,cx,rz,rx in((-15.9,6.1,.9,.45),(-15.5,2.8,.35,.2),(-16.0,2.25,.25,.15),(-18.4,4.2,.25,.25)): wf=np.maximum(wf,(np.clip((1.1-((z-cz)/rz)**2-((x-cx)/rx)**2+.35*n)/.25,0,1)*~back)[...,None])
    c=c*(1-wf)+wood*wf
    # holes in its face: where the pickups went
    def oval(cz,cx,hz,hx,p=4): return np.clip((1-np.abs((z-cz)/hz)**p-np.abs((x-cx)/hx)**p)/.18,0,1)[...,None]*front[...,None]
    h=oval(-7.4,.05,.62,1.85); c=c*(1-h)+rgb(16,12,12)*h
    h=oval(-12.0,.0,1.0,1.95,6); c=c*(1-h)+rgb(18,14,14)*h
    h=oval(-9.75,.0,.66,1.8,3); c=c*(1-h)+(rgb(70,20,22)*(1+.25*fine)*(1-.5*np.clip(np.abs(x)/1.8,0,1)[...,None]))*h; h=oval(-9.7,.15,.62,.85,2.2); junk=np.where((r1>.55)[...,None],rgb(214,172,104),np.where((r2>.35)[...,None],rgb(120,84,50),rgb(40,28,24))); c=c*(1-h)+junk*h
    # the bit of pickguard that is left, its screws and spare holes
    G=sheet([],[[(-13.0,-1.85),(-10.8,-1.9),(-10.1,-4.15),(-10.9,-5.6),(-15.0,-6.6),(-15.6,-5.6),(-15.3,-5.0),(-14.1,-3.6),(-13.9,-2.1)]]); g=(at(G)*front)[...,None]; ed=np.clip(1-np.abs(g-.5)*2.4,0,1); g=np.clip((g-.5)*2.5+.5,0,1); c=c*(1-g)+rgb(24,23,25)*g; c=c*(1-ed*.45)+rgb(170,165,160)*ed*.45
    for cz,cx,rr,t in((-12.45,-2.1,.17,.8),(-13.3,-3.75,.17,.8),(-14.35,-4.75,.2,.8),(-10.75,-4.1,.12,.5),(-12.1,-4.45,.12,.5)): h=(np.clip((rr-np.hypot(z-cz,x-cx))/.05,0,1)*front)[...,None]; c=c*(1-h)+t*h
    h=(at(sheet([(-11.85,-4.2,-11.1,-3.45,.09)]))*front)[...,None]; c=c*(1-h)+.6*h
    sh=np.asarray(Image.fromarray((lum(a2)*255).astype('u1')).filter(ImageFilter.MaxFilter(11)).filter(ImageFilter.MinFilter(11)).filter(ImageFilter.GaussianBlur(2)))[...,None].astype('f4')/255; b=enclosed(k2); big=np.asarray(Image.fromarray((b*255).astype('u1')).filter(ImageFilter.MinFilter(5)).filter(ImageFilter.MaxFilter(5)))[...,None].astype('f4')/255
    skin=c*(.4+.6*sh)*(1-big)+np.clip(lum(a2)[...,None],0,1)*.8*big; o0=o.copy(); o[B]=skin[B]
    # pickups: black humbucker, the dead brown one by the neck
    u=box(828,792,896,1024); o[u]=(a2*.95+.02)[u]; u=(box(196,940,318,1016)|box(340,940,396,1016))&~B; o[u]=(rgb(66,34,28)*(.8+.4*lum(a1)[...,None]))[u]; u=box(214,956,308,996)&~B; l=np.clip((lum(a2)-.35)/.3,0,1)[...,None]; o[u]=(rgb(66,34,28)*(1-l)+rgb(120,128,120)*l)[u]
    for u in(box(0,968,44,1024),box(542,924,584,988)): o[u]=rgb(176,176,180)
    # neck: old bare maple, no maker's name
    im=Image.fromarray((o*255).astype('u1')); clean=np.asarray(im.filter(ImageFilter.MaxFilter(15)).filter(ImageFilter.MinFilter(9)))/255.
    u=(box(856,368,968,762)|box(916,850,984,936))&~B&(clean.min(-1)>.3); o[u]=clean[u]
    nk=(neck|grow(neck,3))&~B; lt=nk&((lum(o0)>.3)|u); o[lt]=(o*rgb(226,176,126)/rgb(255,236,206)*(1+.03*fine)*np.clip(1-.05*np.clip(n,0,1.4),.7,1)[...,None])[lt]
    pl=box(708,596,786,700)&(big[...,0]>.5); v=np.median(lum(o)[pl]); o[pl]=np.where(np.abs(lum(o)[pl]-v)[:,None]<.6,v,o[pl]).astype('f4') if pl.any() else o[pl]
    return q,o.clip(0,1).astype('f4')
if __name__=='__main__':
    q=customs.model('stratocaster02'); p=model(); print(len(q.f)-len(p.f),'faces taken out,',len(parts(q))-len(parts(p)),'parts')
