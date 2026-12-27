"""char0.pkl (the parts as put together) -> char.pkl with the face reshaped, its bones moved alike, and repainted"""
import pickle,sys,os,numpy as np
from scipy.ndimage import gaussian_filter as G
sys.path.insert(0,os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from who import *; D=OUT
geo,pics,bones=pickle.load(open(D+'char0.pkl','rb'))
st=lambda a,b,v:(lambda t:t*t*(3-2*t))(np.clip((v-a)/(b-a),0,1))
# where, how far, how wide: x is given for the right side and mirrored
PUSH=[((0,4.95,66.65),(0,-.42,-.06),(.62,.7,.55)),  # fleshy, a little flat
 ((.55,4.3,66.60),(.24,.10,-.04),(.42,.6,.42)),       # broad at the nostrils
 ((.34,4.3,67.8),(.15,-.10,0),(.35,.6,.75)),         # and all the way up
 ((2.45,2.4,67.0),(.20,.16,-.05),(.9,1.0,.8)),       # full flat cheeks
 ((2.2,2.0,65.2),(.22,.12,-.05),(.9,1.3,.8)),        # and a full round jaw
 ((1.3,3.3,64.4),(.16,.10,0),(.9,.9,.5)),
 ((1.45,3.5,69.35),(0,.10,-.06),(1.1,.8,.4)),
 ((2.05,3.1,68.5),(0,-.02,-.10),(.35,.6,.4)),        # outer corners of the eyes a little down
 ((.45,4.3,65.95),(0,.03,.0),(.6,.6,.12))]
LONG=.95
def field(p,long=True):
    p=np.atleast_2d(p).astype('f8'); d=np.zeros_like(p); s=np.where(p[:,0]<0,-1.,1.); a=np.abs(p[:,0])
    top=st(63.2,64.6,p[:,2])*(1-st(70.5,73,p[:,2])*.6); d[:,0]+=p[:,0]*.055*top
    for (x,y,z),(u,v,w),(i,j,k) in PUSH:
        g=np.exp(-((a-x)/i)**2-((p[:,1]-y)/j)**2-((p[:,2]-z)/k)**2)*st(62.9,63.7,p[:,2])
        d[:,0]+=s*u*g*np.clip(a/.15,0,1); d[:,1]+=v*g; d[:,2]+=w*g
    if long: d[:,2]-=np.interp(p[:,2],[63.9,65.0,65.45,66.0,66.8],[LONG,.42,.30,.24,0])*st(-1.2,2.4,p[:,1])*(p[:,2]>61.5); d[:,1]+=.12*(1-st(64.0,65.2,p[:,2]))*st(1.5,3,p[:,1])*st(62.9,63.7,p[:,2]) # the long chin
    # eyes half shut: the lids drawn toward a line a little below the middle, the upper one most
    e=np.exp(-((a-1.5)/.95)**4-((p[:,2]-68.45)/.75)**4)*(p[:,1]>1.8); h=p[:,2]-68.33; d[:,2]-=e*h*np.where(h>0,.38,.14); d[:,1]+=.05*e
    return d
def smooth_normals(p,f):
    key=np.unique(np.round(p*500).astype(int),axis=0,return_inverse=True)[1].ravel(); n=np.cross(p[f[:,1]]-p[f[:,0]],p[f[:,2]]-p[f[:,0]]); acc=np.zeros((key.max()+1,3))
    for j in range(3): np.add.at(acc,key[f[:,j]],n)
    n=acc[key]; return n/np.maximum(np.linalg.norm(n,axis=1,keepdims=True),1e-9)
def level(k,p,q):
    '''the lips closed on one level line, a little wider: each lip moved whole, fading out above and below'''
    line=lambda x:np.interp(x,[0,.5,1.05,1.3],[65.27,65.30,65.29,65.33]); a=np.abs(p[:,0]); up=p[:,2]>65.605-.06*(a<.3)-.03*(a>1.1)
    g=geo['head_skin']
    if k=='head_skin': up=np.array([sum(w for b,w in zip(bs,ws) if 'liptop' in b or b=='bone_head.mesh')>sum(w for b,w in zip(bs,ws) if 'lowlip' in b or 'jaw' in b) for bs,ws in zip(g['b'],g['w'])])|((p[:,2]>65.7)&(p[:,1]>2))
    rim=lambda pts:np.interp(a,[0,.5,1.06,1.27],pts); now=np.where(up,rim([65.55,65.64,65.66,65.60]),rim([65.54,65.62,65.57,65.57]))
    z0=now-np.interp(now,[63.9,65.0,65.45,66.0,66.8],[LONG,.42,.30,.24,0]); d=line(a)-z0; f=np.exp(-((p[:,2]-now)/.42)**2)*np.exp(-(a/1.7)**6)*(p[:,1]>2.6)
    q[:,2]+=d*f; q[:,0]+=np.sign(p[:,0])*.10*np.clip(a/1.2,0,1)*f; return q
new={}
for k in('head_skin','eyebrows','mouth','patch','hair','eyes'):
    g=geo[k]; p=g['p'].copy(); q=p.copy()
    if k=='eyes':
        for s in(-1,1): m=np.sign(p[:,0])==s; c=np.array([[1.49*s,2.49,68.41]]); q[m]+=[field(c)[0,0],0,-.03]
    elif k=='hair': q+=field(p)*np.array([1,.6,.3])*st(62,66,p[:,2])[:,None]
    else: q+=field(p)
    if k=='head_skin': q=level(k,p,q); hi=q[:,2]>69.9; q[hi,2]=69.9+(q[hi,2]-69.9)*.62; q[hi,:2]*=(1-.05*np.clip((q[hi,2]-69.9)/1.5,0,1))[:,None] # the scalp inside the crown
    if k=='eyebrows': # straight and thick from the nose, falling away outside
        a=np.abs(q[:,0]); fit=np.polyfit(a,q[:,2],2); mid=np.polyval(fit,a); t=np.clip((a-.5)/2,0,1); q[:,2]=np.interp(t,[0,.3,.65,.85,1.1],[69.12,69.20,69.31,69.25,69.02])+np.clip((q[:,2]-mid)*1.0,-.19,.21)*(1-.35*t); m_=a<.62; q[m_,2]=69.14+(q[m_,2]-69.14)*.9
        # keep them on the skin
    if k=='hair': # up under the hat; longer and looser behind
        u=np.clip((q[:,2]-68.2)/1.0,0,1); u=u*u*(3-2*u); q[:,2]+=u*(70.1-q[:,2]); rad=np.hypot(q[:,0]/3.95,(q[:,1]+.25)/4.4); keep=np.minimum(1,1/np.maximum(rad,1e-6)); q[:,0]*=1-u*(1-keep); q[:,1]=(q[:,1]+.25)*(1-u*(1-keep))-.25
        d=np.clip(66.4-q[:,2],0,None); q[:,2]-=d*.34; q[:,0]*=1+.045*d; q[:,1]-=.05*d; q[:,0]+=np.sign(q[:,0])*np.clip(q[:,1]+.2,0,2)*.35*(q[:,2]<65.6); q[:,1]=np.where((q[:,1]>-.2)&(q[:,2]<65.6),-.2+(q[:,1]+.2)*.35,q[:,1])
    if k=='patch': c=q.mean(0); q=c+(q-c)*[.62,.8,.60]+[0,-.03,.24] # only a tuft
    if k=='hair': # fuller, so the neck stands in it
        d=np.clip(67.4-q[:,2],0,2.4)/2.4; q[:,0]*=1+.10*d; q[:,1]-=.12*d
        lim=np.interp(q[:,2],[60,62,64.5,66.5,68],[3.5,3.9,3.95,3.75,3.6]); a=np.abs(q[:,0]); q[:,0]=np.sign(q[:,0])*np.where(a>lim,lim+(a-lim)*.25,a) # lies in, no wings
    old=smooth_normals(p,g['f']); nn=g['n']+smooth_normals(q,g['f'])-old; g['n']=nn/np.maximum(np.linalg.norm(nn,axis=1,keepdims=True),1e-9); g['p']=q; new[k]=(p,q)
print({k:round(float(np.linalg.norm(b-a,axis=1).max()),2) for k,(a,b) in new.items()})
t=geo['torso']['p']; hi=t[:,2]>59.7; t[hi,2]=59.7+(t[hi,2]-59.7)*.55 # a low band collar
FACE=('brow','cheek','crease','lip','nose','lid','chin','glasses','forehead','facehair','teeth')
out=[]
for n,p,w in bones:
    w=np.array(w); c=w[3,:3]
    if n in('bone_L-eye.mesh','bone_R-eye.mesh'): w[3,:3]+= [field(np.array([[np.sign(c[0])*1.49,2.49,68.41]]))[0,0],0,-.03]
    elif n in('bone_L-lid.mesh','bone_R-lid.mesh'): w[3,:3]+=[field(c)[0,0],0,-.03] # turns about the eye, so goes with it
    elif any(q in n for q in FACE) and 63<c[2]<72 and abs(c[0])<4: w[3,:3]+=field(c)[0]
    out.append((n,p,w))
bones=out
# paint: where on the face every point of a picture lies
def lay(g,pos,h,w):
    m=np.full((h,w,3),np.nan); uv=g['uv']*[w,h]-.5
    for t in g['f']:
        a,b,c=uv[t]; x0,y0=np.floor(np.minimum(np.minimum(a,b),c)).astype(int); x1,y1=np.ceil(np.maximum(np.maximum(a,b),c)).astype(int); den=(b[1]-c[1])*(a[0]-c[0])+(c[0]-b[0])*(a[1]-c[1])
        if abs(den)<1e-9: continue
        X,Y=np.meshgrid(np.arange(x0,x1+1),np.arange(y0,y1+1)); u=((b[1]-c[1])*(X-c[0])+(c[0]-b[0])*(Y-c[1]))/den; v=((c[1]-a[1])*(X-c[0])+(a[0]-c[0])*(Y-c[1]))/den; o=1-u-v; k=(u>-.02)&(v>-.02)&(o>-.02)
        m[Y[k]%h,X[k]%w]=(u[...,None]*pos[t[0]]+v[...,None]*pos[t[1]]+o[...,None]*pos[t[2]])[k]
    from scipy.ndimage import distance_transform_edt as E
    bad=np.isnan(m[...,0]); i=E(bad,return_distances=False,return_indices=True); return m[i[0],i[1]]
r=np.random.default_rng(3); raw=pickle.load(open(D+'char0.pkl','rb'))[1]
def put(k,rgb): o=raw[k].copy(); o[...,:3]=np.clip(rgb,0,255); pics[k]=o
# the face takes most of its picture: the picture is laid out anew, close features large
from PIL import Image
g=geo['head_skin']; old_uv=g['uv'].astype('f8').copy(); KU=([-1,0,.20,.33,.67,.80,1,2],[-1,0,.06,.13,.87,.94,1,2]); KV=([-1,0,.26,.86,1,2],[-1,0,.05,.95,1,2])
g['uv']=np.stack([np.interp(old_uv[:,0],*KU),np.interp(old_uv[:,1],*KV)],1).astype('f4'); N_=512
o3=np.c_[old_uv,np.zeros(len(old_uv))]; U=lay(g,o3,N_,N_); src=raw['head_skin'][...,:3].astype('f8'); hh,ww=src.shape[:2]
from scipy.ndimage import map_coordinates as MC
im=np.stack([MC(src[...,c],[U[...,1]*hh-.5,U[...,0]*ww-.5],order=1,mode='wrap') for c in range(3)],-1)
P=lay(g,new['head_skin'][0],N_,N_); Q=lay(g,new['head_skin'][0]+field(new['head_skin'][0],False),N_,N_); X,Y,Z=Q[...,0],Q[...,1],Q[...,2]; x=np.abs(X); y=Y; z=Z; front=st(.2,1.2,y)
bp=lay(geo['body_skin'],geo['body_skin']['p'],*raw['body_skin'].shape[:2]); chest=(abs(bp[...,0])<3)&(bp[...,2]>58.5)&(bp[...,2]<62)&(bp[...,1]>-1)
want=np.median(raw['body_skin'][...,:3][chest],0); have=np.median(im[(z>62.5)&(z<72)&(y>-1)],0); im=im*(want/have)**.9
# the old picture's plain shapes softened: its lips, its liner about the eyes, its hard cheek
skin=np.array([226,184,163.]); eye=np.exp(-((x-1.45)/1.05)**4-((z-68.45)/.75)**4)*front; dark=np.clip((150-im.mean(-1))/90,0,1)*eye; im=im*(1-dark[...,None]*.8)+np.array([128,86,70])*dark[...,None]*.8
im=im*.30+skin*.70
def seg(pts,w0,w1=None): # nearness to a line drawn on the face, from w0 wide to w1
    pts=np.array(pts,float)
    if len(pts)>2:
        from scipy.interpolate import CubicSpline; pts=CubicSpline(np.arange(len(pts)),pts)(np.linspace(0,len(pts)-1,5*len(pts)))
    w1=w0 if w1 is None else w1; best=np.zeros_like(x); n=len(pts)-1
    for i in range(n):
        a,b=pts[i],pts[i+1]; d=b-a; t=np.clip(((x-a[0])*d[0]+(z-a[1])*d[1])/(d@d),0,1); r_=np.hypot(x-a[0]-t*d[0],z-a[1]-t*d[1]); w=w0+(w1-w0)*(i+t)/n; best=np.maximum(best,np.exp(-(r_/w)**2))
    return best*front
def dk(m,c,k): 
    global im; m=np.clip(m*k,0,1)[...,None]; im=im*(1-m)+im*np.array(c)*m
def lt(m,k):
    global im; im=im+np.clip(m,0,1)[...,None]*k*np.array([1,.93,.86])
blob=lambda cx,cz,wx,wz:np.exp(-((x-cx)/wx)**2-((z-cz)/wz)**2)*front
ex=1.49+field(np.array([[1.49,2.49,68.41]]))[0,0]; ez=68.38
# sockets, lid fold, a soft shadow below
dk(blob(.84,68.78,.30,.42),(.70,.57,.51),.75); dk(blob(ex,69.02,.95,.2),(.80,.69,.63),.55)
dk(seg([(ex-.74,68.44),(ex-.45,68.76),(ex,68.90),(ex+.45,68.80),(ex+.88,68.46)],.07,.06),(.50,.36,.31),.8); lt(blob(ex+.05,69.06,.6,.10),7)
dk(seg([(ex-.74,68.22),(ex-.35,67.88),(ex+.1,67.78),(ex+.55,67.92),(ex+.85,68.16)],.13),(.80,.67,.63),.5); lt(blob(ex,67.52,.7,.14),6)
# nose: broad, soft sided, light down it
dk(blob(.70,67.75,.16,.70),(.78,.66,.60),.65); dk(seg([(.96,67.00),(1.14,66.84),(1.14,66.58),(.98,66.42)],.10),(.76,.62,.57),.5); dk(blob(.0,66.40,.7,.11),(.68,.52,.47),.75); dk(blob(.47,66.47,.25,.11),(.24,.15,.13),1.0); lt(blob(0,67.6,.17,.8),12); lt(blob(0,66.95,.28,.18),16); im+=blob(.2,66.85,.8,.4)[...,None]*np.array([7,-5,-5])
# a hint of the fold, cheeks with colour, no hollows
dk(seg([(1.14,66.80),(1.42,66.45),(1.62,66.05)],.16,.10),(.76,.62,.57),.42); lt(blob(2.15,67.3,.7,.35),8); im+=blob(2.15,66.7,.8,.6)[...,None]*np.array([7,-7,-6]); dk(blob(3.0,65.6,.6,1.1),(.80,.68,.62),.55)
# groove, lips with some fullness, corners, chin
dk(blob(0,66.12,.10,.16),(.80,.68,.63),.6); mz=65.60; rag=np.interp(x,[0,.5,1.04,1.24],[65.55,65.63,65.62,65.59])
lipu=(x<1.25)*np.clip(1-np.abs(z-(rag+.14))/(.20*np.clip(1.05-(x/1.28)**2,0,1)+1e-3),0,1); lipl=(x<1.15)*np.clip(1-np.abs(z-(rag-.18))/(.25*np.clip(1.05-(x/1.2)**2,0,1)+1e-3),0,1)
m=np.clip(lipu*2.2,0,1)[...,None]*front[...,None]*.75; im=im*(1-m)+np.array([176,108,98])*m; m=np.clip(lipl*2.0,0,1)[...,None]*front[...,None]*.7; im=im*(1-m)+np.array([204,134,120])*m
dk(seg([(0,65.55),(.5,65.63),(1.04,65.62),(1.24,65.59)],.055,.04),(.32,.18,.16),.9); dk(blob(1.30,mz,.11,.12),(.60,.46,.42),.7); dk(blob(0,65.08,.7,.10),(.74,.60,.55),.75); lt(blob(0,64.55,.6,.25),8)
gr=r.standard_normal(z.shape); line=65.1+.55*np.clip(x-1.2,0,3)+1.0*st(2.4,3.3,x); beard=(1-st(-.5,.5,z-line))*st(-.8,.6,y)*st(63.0,63.6,z)
lip=st(65.95,66.12,z)*(1-st(66.40,66.58,z))*(1-st(1.35,1.75,x))*st(1.5,2.6,y); mouth=np.exp(-((z-65.58)/.34)**4)*(x<1.32) # five o'clock: jaw, chin and throat, lighter on the lip, grain in it
beard=(1-st(-.5,.6,z-line))*st(-1.0,.5,y)*st(62.9,63.7,z)*(1-mouth); b=np.clip(np.clip(beard*.76+lip*.46,0,.85)*np.clip(1+.20*G(gr,.6)/.42,.5,1.5),0,.92); im=im*(1-b[...,None])+np.array([60,52,52])*b[...,None]; im*=(1+.014*G(gr,1.2)/.22)[...,None]
# under the jaw it is dark, so the chin stands clear of the neck
under=(1-st(63.0,63.9,z))*st(-2.5,1.0,y); dk(under,(.66,.53,.47),.9)
# temples: hair starts before the ear and runs up under the hat, all of the scalp behind it
edge=np.interp(z,[66.8,67.6,68.6,69.6,71],[.45,.6,.95,1.5,1.7]); cap=st(-.12,.12,edge-y)*st(66.9,67.4,z)*(x>2.2); back=(y<-1.4)*st(64.6,65.4,z)*(x<3.55); ear=(x>3.32)&(y>-1.7)&(y<.75)&(z<69.2)
cap=np.clip(np.maximum(cap,back),0,1)*~ear; tone=np.array([62,42,29])*(1+.25*G(gr,(3,.6))/.24)[...,None]; im=im*(1-cap[...,None])+tone*cap[...,None]
im=np.clip(im,0,255); pics['head_skin']=np.dstack([im,np.full(im.shape[:2],255.)]).astype('u1'); Image.fromarray(pics['head_skin']).save(D+'facetex.png')
# chest, neck and hands in the face's colour; the neck's cords, the collar bones, the shade of the jaw
bh,bw=raw['body_skin'].shape[:2]; B0=raw['body_skin'][...,:3].astype('f8')*((skin*.97/want)**.92); X_,Y_,Z_=np.abs(bp[...,0]),bp[...,1],bp[...,2]; fr=st(-1.5,.5,Y_)
def cord(a,b,w): a,b=np.array(a),np.array(b); d=b-a; t=np.clip(((X_-a[0])*d[0]+(Z_-a[1])*d[1])/(d@d),0,1); return np.exp(-(np.hypot(X_-a[0]-t*d[0],Z_-a[1]-t*d[1])/w)**2)*fr
def bd(m,c,k): 
    global B0; m=np.clip(m*k,0,1)[...,None]; B0=B0*(1-m)+B0*np.array(c)*m
bd((Z_>60.2)*st(60.2,63.4,Z_)*(X_<4.5),(.60,.48,.43),.95); bd(cord((.42,59.9),(2.4,63.2),.28),(.70,.57,.52),.7); bd(cord((.55,59.55),(5.4,60.2),.24),(.64,.51,.46),.8); B0+=cord((.8,59.95),(5.2,60.65),.2)[...,None]*14; bd(np.exp(-(X_/.22)**2-((Z_-59.7)/.35)**2)*fr,(.6,.48,.43),.9); bd(np.exp(-(X_/.25)**2)*(Z_<59)*(Z_>50)*fr,(.78,.66,.61),.6)
pics['body_skin']=raw['body_skin'].copy(); pics['body_skin'][...,:3]=np.clip(B0,0,255)
# a white tee in the open shirt, only where it shows: the skin it covers becomes a piece of its own, drawn from the front
g=geo['body_skin']; F=g['f']; mid=g['p'][F].mean(1); panel=(g['n'][F].mean(1)[:,1]>.1)&(np.abs(mid[:,0])<6)&(mid[:,2]>46)&(mid[:,2]<62)
ids=np.unique(F[panel]); at=np.full(len(g['p']),-1); at[ids]=np.arange(len(ids)); X0,X1,Z0,Z1=-4.4,4.4,50.2,63.6; N2=256
T=dict(p=g['p'][ids].copy(),n=g['n'][ids].copy(),w=g['w'][ids].copy(),b=[g['b'][i] for i in ids],f=at[F[panel]],c=len(ids)); T['uv']=np.stack([(T['p'][:,0]-X0)/(X1-X0),(Z1-T['p'][:,2])/(Z1-Z0)],1).astype('f4')
was=lay(T,np.c_[g['uv'][ids],np.zeros(len(ids))].astype('f8'),N2,N2); own=np.stack([MC(B0[...,c],[was[...,1]*bh-.5,was[...,0]*bw-.5],order=1,mode='nearest') for c in range(3)],-1)
zz,xx=np.mgrid[:N2,:N2]; xx=X0+(xx+.5)/N2*(X1-X0); zz=Z1-(zz+.5)/N2*(Z1-Z0); ax=np.abs(xx)
neck=60.05+.10*ax**2; d_=neck-zz; on=st(-.05,.05,d_); L=own.mean(-1); L=np.clip(L/np.median(L[on>.5]),.6,1.15); band=st(.40,.46,d_)
fold=.5*np.sin(xx*2.1+.5*np.sin(zz*.9)+G(r.standard_normal((N2,N2)),14)*22)*np.clip((58-zz)/5,0,1)
light=.93+.35*(L-1)+.05*fold-.10*np.exp(-((d_-.50)/.07)**2)+.03*np.sin(xx*46)*(1-band)-.20*st(2.2,3.8,ax)-.13*np.exp(-(ax/.45)**2)*np.exp(-((zz-55)/2.4)**2)
cloth=np.array([226,221,210.])*np.clip(light,.35,1.08)[...,None]; own=own*(1-.30*np.exp(-(np.clip(-d_,0,9)/.22)**2))[...,None]; o=own*(1-on[...,None])+cloth*on[...,None]
geo['tee']=T; pics['tee']=np.dstack([np.clip(o,0,255),np.full((N2,N2),255.)]).astype('u1'); Image.fromarray(pics['tee']).save(D+'teetex.png'); g['f']=F[~panel]
for q in(g,T): # what the shirt covers stays inside it
    a=np.abs(q['p'][:,0]); q['p']=q['p']-q['n']*(.22*st(2.3,3.0,a)*(a<6)*(q['p'][:,2]>47)*(1-st(57.8,58.8,q['p'][:,2])))[:,None]
# hair: loose waves
im=raw['hair'][...,:3].astype('f8'); L=im.mean(-1); L=L/np.percentile(L,95); ph=G(r.standard_normal(L.shape),5); ph/=ph.std(); HP=lay(geo['hair'],new['hair'][1],*L.shape); an=np.arctan2(HP[...,0],-HP[...,1]-.5); rip=np.sin(an*34+1.3*np.sin(HP[...,2]*1.9+ph)+ph*.8)
put('hair',255*np.clip(L*(1+.22*rip+.08*r.standard_normal(L.shape)),.10,1.3)[...,None]*np.array([.31,.205,.135]))
im=raw['eyebrows'][...,:3].astype('f8'); L=im.mean(-1,keepdims=True); put('eyebrows',L/np.percentile(L,90)*np.array([84,58,42]))
im=raw['eyes'][...,:3].astype('f8'); h,w=im.shape[:2]; YY,XX=np.mgrid[:h,:w]; rr=np.hypot(XX-w*.484,YY-h*.488)/w; iris=(1-st(.125,.145,rr))[...,None]; put('eyes',im*(1-iris)*.88+iris*im*np.array([.46,.33,.21]))
pickle.dump((geo,pics,bones),open(D+'char.pkl','wb'))
