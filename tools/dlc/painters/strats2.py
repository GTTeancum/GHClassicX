"""More Strats: a cherry burst and an orange on the plain blue ones' parts, and a famous worn one"""
import customs,contextlib,io; from customs import *; from types import SimpleNamespace as NS
def pic(m,f):
    g=rbg.B+f'{m}/{f}/gen/'; d=[z for z in os.listdir(g) if '_mask' not in z][0]; a,b=picture(g+d); return up(a),(up(b) if b is not None else np.zeros((N,N),'f4'))
def blur(a,n):
    a=np.asarray(a,'f4'); r=int(n*3)+1; k=np.exp(-np.arange(-r,r+1)**2/(2*n*n)); k/=k.sum(); f=lambda v:np.convolve(np.pad(v,r,'edge'),k,'valid'); return np.apply_along_axis(f,0,np.apply_along_axis(f,1,a)).astype('f4')
def noise(seed,*sizes):
    r=np.random.default_rng(seed); o=0
    for n,w in sizes: o=o+w*np.asarray(Image.fromarray(r.normal(0,1,(n,n)).astype('f4')).resize((N,N),Image.BICUBIC))
    return o
def ramp(t,stops):
    t=np.clip(t,0,1); return np.stack([np.interp(t,[s[0] for s in stops],[s[1][c]/255 for s in stops]) for c in range(3)],-1).astype('f4')
def places(q,faces): # where on the guitar each speck of the picture lies: across, along, and which way it faces
    M=np.full((N,N,3),np.nan,'f4'); sure=np.zeros((N,N),bool)
    for t in q.f[faces]:
        u=q.v['uv'][t]*N; P=q.v['p'][t]; no=q.v['n'][t][:,1].mean(); x0,y0=np.floor(u.min(0)).astype(int)-1; x1,y1=np.ceil(u.max(0)).astype(int)+1
        x,y=np.meshgrid(np.arange(max(x0,0),min(x1,N-1)+1),np.arange(max(y0,0),min(y1,N-1)+1)); D=(u[1,1]-u[2,1])*(u[0,0]-u[2,0])+(u[2,0]-u[1,0])*(u[0,1]-u[2,1])
        if abs(D)<1e-9: continue
        X,Y=x+.5,y+.5; a=((u[1,1]-u[2,1])*(X-u[2,0])+(u[2,0]-u[1,0])*(Y-u[2,1]))/D; b=((u[2,1]-u[0,1])*(X-u[2,0])+(u[0,0]-u[2,0])*(Y-u[2,1]))/D; c=1-a-b; inside=(a>=-.001)&(b>=-.001)&(c>=-.001); ok=inside|((a>-.12)&(b>-.12)&(c>-.12)&~sure[y,x]); sure[y[inside],x[inside]]=True
        M[y[ok],x[ok],0]=(a*P[0,0]+b*P[1,0]+c*P[2,0])[ok]; M[y[ok],x[ok],1]=(a*P[0,2]+b*P[1,2]+c*P[2,2])[ok]; M[y[ok],x[ok],2]=no
    return M
class Sheet: # a drawing on the guitar's face, 60 dots a unit; text runs toward the neck, its top to the thick strings
    K=60; X0,Z0=-8,-20
    def __init__(s): s.im=Image.new('L',(20*s.K,16*s.K)); s.d=ImageDraw.Draw(s.im)
    def text(s,words,font,size,x,z,turn=0,squeeze=1):
        f=ImageFont.truetype('C:/Windows/Fonts/'+font,int(size*s.K)); b=f.getbbox(words); t=Image.new('L',(b[2]-b[0]+20,b[3]-b[1]+20)); ImageDraw.Draw(t).text((10-b[0],10-b[1]),words,font=f,fill=255); t=t.resize((int(t.width*squeeze),t.height)).rotate(turn,Image.BICUBIC,expand=True)
        p=(int((z-s.Z0)*s.K)-t.width//2,int((8-x)*s.K)-t.height//2); s.im.paste(255,p,t); return s
    def on(s,M,front=True):
        a=np.asarray(s.im.filter(ImageFilter.GaussianBlur(1.6))).astype('f4')/255; ok=np.isfinite(M[...,0])&((M[...,2]>.35) if front else True); u=np.clip(((np.nan_to_num(M[...,1])-s.Z0)*s.K).astype(int),0,a.shape[1]-1); v=np.clip(((8-np.nan_to_num(M[...,0]))*s.K).astype(int),0,a.shape[0]-1); return np.where(ok,a[v,u],0)[...,None]
AMBER=(190,120,46) # the fretboard of Rallye Orange and Cherry Sunburst: maple, dark as in Rallye Orange's photo
def paint(which,board=AMBER):
    kind,m=which.split('_'); two=m=='hss'
    with contextlib.redirect_stdout(io.StringIO()): q,o=customs.paint('blue_'+m)
    a1,_,_=source('stratocaster01'); a2,g2,k2=source('stratocaster02'); body,neck,hw=classes(q); P=parts(q); bare=enclosed(k2)[...,None]; s=N/1024
    gi=Image.fromarray((g2*255).astype('u1')).filter(ImageFilter.MaxFilter(9)).filter(ImageFilter.MinFilter(9)); guard=np.clip((np.asarray(gi)/255.-.5)*2.2+.5,0,1).astype('f4')[...,None]
    box=lambda x0,y0,x1,y1:(lambda z:(z.__setitem__((slice(int(y0*s),int(y1*s)),slice(int(x0*s),int(x1*s))),True),z)[1])(np.zeros((N,N),bool))
    shade=np.clip(lum(a2)[...,None],0,1); B=(grow(body,3)&~grow(neck,1)&~(hw&~body))|(body&~neck); line=np.clip(1-np.abs(guard-.5)*2.4,0,1)
    sb,edge=pic('stratocaster02','sunburstwhite'); grain=lum(sb); inner=(edge<.1)&body; grain=np.clip(grain/np.median(grain[inner]),.8,1.15); grain=(1+(grain-1)*(1-np.clip(blur(edge,2)*1.6,0,1)))[...,None]
    def skin(coat,plate):
        o[B]=((coat*(.35+.65*shade)*(1-guard)+plate*guard)*(1-bare)+np.clip(lum(a2)[...,None],0,1)*.8*bare)[B]
    white=np.repeat(shade,3,2)*rgb(244,244,240)
    if kind=='cherry':
        t=np.clip(.5*blur(edge,5)+.5*blur(edge,11),0,1); skin(ramp(t,[(0,(238,146,44)),(.16,(232,120,34)),(.38,(206,52,22)),(.62,(158,16,18)),(1,(84,6,14))])*grain,white)
    if kind=='rallye':
        mint=np.repeat(shade,3,2)*rgb(214,236,214); mint=mint*(1-line*.75)+.10*line*.75; skin(np.zeros((N,N,3),'f4')+rgb(222,48,16),mint)
        for b in(box(196,940,396,1016)&~grow(body,3),): o[b]=np.clip(lum(a1)[...,None]*1.06,0,1).repeat(3,2)[b]
        if not two: o[box(0,968,44,1024)]=.97
        nb=(neck|grow(neck,3))&~body&~box(0,0,692,168); warm=(lum(o)>.35)&nb; o[warm]=(o*rgb(255,226,180)/rgb(255,248,236))[warm]
    if kind!='srv': # a maple fretboard with black dots
        l=lum(a1)[...,None]; ml=rgb(*board)*(1+.05*noise(8,(24,1))[...,None]*0+.03*np.asarray(Image.fromarray(np.random.default_rng(4).normal(0,1,(128,12)).astype('f4')).resize((N,N),Image.BICUBIC))[...,None])
        fr=np.clip((l-.24)/.14,0,1); dot=np.clip((l-.60)/.12,0,1); w=ml*(1-fr)+rgb(150,142,128)*fr; w=w*(1-dot)+.05*dot; b=box(14,0,692,160); w=np.where(box(0,0,14,168)[...,None],o,w); o[b]=w[b]
    if kind=='srv':
        gi=Image.fromarray((g2*255).astype('u1')).filter(ImageFilter.MaxFilter(17)).filter(ImageFilter.MinFilter(17)).filter(ImageFilter.GaussianBlur(1)); guard=np.clip((np.asarray(gi)/255.-.5)*2.2+.5,0,1).astype('f4')[...,None]; line=np.clip(1-np.abs(guard-.5)*2.4,0,1)
        M=places(q,P[0]); x,z,face=np.nan_to_num(M[...,0]),np.nan_to_num(M[...,1]),np.nan_to_num(M[...,2]); front=face>.35; back=face<-.35
        n=noise(21,(20,.55),(56,.5),(130,.45),(300,.25)); fine=noise(22,(90,.5),(220,.6)); streak=np.asarray(Image.fromarray(np.random.default_rng(6).normal(0,1,(N,26)).astype('f4')).resize((N,N),Image.BICUBIC))
        t=np.clip(.6*blur(edge,4)+.4*blur(edge,10),0,1); coat=ramp(t,[(0,(172,88,34)),(.2,(160,66,24)),(.42,(128,30,16)),(.66,(52,14,10)),(1,(20,14,12))])*grain*(1+.05*fine[...,None])
        # bare wood: the arm's side from the lower bout up to the horn; then every edge; then chips
        arm=np.exp(-((x-4.6-.05*(z+10))/1.5)**2)*np.clip((z+17.5)/2.5,0,1)*np.clip((-3.4-z)/2.5,0,1)*front; rim=np.clip((t-.55)/.45,0,1); low=np.exp(-((z+17.6)/1.7)**2)*front; side=(~front&~back)*1.
        old=np.clip((np.abs(a1-a1.mean(-1,keepdims=True)).sum(-1)-.08)/.2,0,1)
        k=2.6*arm+.9*rim*(x>0)+.55*rim+.7*low+.75*side+.9*old+.35*back*rim+n*.75; wood=np.clip((k-1.55)/.22,0,1)[...,None]; under=np.clip((k-1.15)/.2,0,1)[...,None]
        raw=rgb(176,140,100)*(1+.045*streak[...,None]+.07*fine[...,None]); raw=raw*(1-.35*np.clip(n-.5,0,1))[...,None]+0; raw=raw*(1-.30*np.clip(noise(33,(14,.8),(40,.5),(110,.3)),0,1.2))[...,None]*(1-np.array([0,.05,.12],'f4')*np.clip(noise(34,(10,1),(30,.4)),0,1)[...,None]); raw=np.where((arm>.5)[...,None],raw*rgb(255,250,240)*1.06,raw*rgb(226,200,170)/1.)
        coat=coat*(1-under)+rgb(104,54,26)*(1+.1*fine[...,None])*under; coat=coat*(1-wood)+raw*wood
        # the black guard, its letters and the sticker below the bridge
        plate=np.repeat(.055+.02*shade,3,2); plate=plate*(1-line*.5)+rgb(150,140,110)*line*.5; sc=((lum(a2)<.72)&grow(guard[...,0]>.6,1))[...,None]; plate=np.where(sc,rgb(88,72,44),plate)
        L=Sheet().text('S',FONT,3.3,-3.0,-10.75,8).text('R',FONT,2.9,-2.75,-9.05,8).text('V',FONT,2.9,-2.6,-7.35,8).on(M)
        o0=o.copy(); skin(coat/(.35+.65*shade)*(.55+.45*shade),plate); o[B]=(o*(1-L*guard)+rgb(232,228,214)*L*guard)[B]
        d=np.isfinite(M[...,0])&front&(np.abs(x-.0)<1.75)&(z<-15.12)&(z>-16.25); st=Sheet().text('Custom',FONT2,.62,0,0,0); a=np.asarray(st.im)
        T=Image.new('L',(35*8,90)); D=ImageDraw.Draw(T); f=ImageFont.truetype('C:/Windows/Fonts/'+FONT2,82); D.text((140,46),'Custom',font=f,fill=255,anchor='mm'); T=np.asarray(T.filter(ImageFilter.GaussianBlur(2)))/255.; u=np.clip(((1.75-x)*80).astype(int),0,279); v=np.clip(((-15.12-z)*80).astype(int),0,89); st=(rgb(24,18,40)+(rgb(236,232,226)-rgb(24,18,40))*T[v,u][...,None]); rimm=(np.abs(x)>1.68)|(z>-15.18)|(z<-16.18); st=np.where(rimm[...,None],rgb(196,150,160),st); o[d]=st[d].astype('f4')
        # gold on what is chrome, old white on the plastic
        gold=lambda v:np.clip(np.stack([v*1.02,v*.80,v*.42],-1)+.12*np.clip(v-.6,0,1)[...,None],0,1); hard=hw&~body; keep=np.zeros((N,N),bool); knobs=np.zeros((N,N),bool)
        for g in P[2:]:
            u=q.v['uv'][np.unique(q.f[g])]*1024; w=cover(q,g)
            if u[:,1].min()>930 and u[:,0].max()<400: keep|=w
            if abs(u.max(0)-[536,957]).max()<2: knobs|=w
        tip=box(0,968,44,1024)|box(836,890,876,985)|TIP; gm=(hard&~keep&~knobs&~tip)|(grow(hard,2)&~B&~neck&~keep&~knobs&~tip); o[gm]=gold(lum(o0)*.92)[gm]; jack=(bare[...,0]>.5)&B&(guard[...,0]<.3); o[jack]=gold(lum(a2)*.85)[jack]
        cream=rgb(240,226,190); o[keep|knobs|tip]=(o0*cream)[keep|knobs|tip]
        nk=(neck|grow(neck,3))&~body; head=nk&(lum(o0)>.35)&~box(0,0,692,168); o[head]=(o0*rgb(206,150,92)*(1+.025*fine[...,None])*np.clip(1-.07*np.clip(n,0,1.5),.6,1)[...,None])[head]; b=box(14,0,692,168)&(lum(o0)<.4); o[b]=(o0*.72)[b]
        # his bridge is a left-handed one: the arm is on the thick strings' side
        g=np.unique(q.f[P[2]]); q=NS(v=q.v.copy(),f=q.f.copy(),local=q.local); q.v['p'][g,0]=-.28*2-q.v['p'][g,0]; q.v['n'][g,0]*=-1; q.f[P[2]]=q.f[P[2]][:,::-1]
    return q,o.clip(0,1).astype('f4')
FONT,FONT2='MTCORSVA.TTF','BRUSHSCI.TTF'
TIP=np.zeros((N,N),bool); TIP[462:494,271:292]=True
