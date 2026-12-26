"""char0.pkl (the parts as put together) -> char.pkl with the face reshaped, its bones moved alike, and repainted"""
import pickle,sys,os,numpy as np
from scipy.ndimage import gaussian_filter as G
sys.path.insert(0,os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from who import *; D=OUT
geo,pics,bones=pickle.load(open(D+'char0.pkl','rb'))
st=lambda a,b,v:(lambda t:t*t*(3-2*t))(np.clip((v-a)/(b-a),0,1))
# where, how far, how wide: x is given for the right side and mirrored
PUSH=[((2.55,2.3,66.7),(.42,.34,0),(1.1,1.3,1.0)),   # full cheeks
 ((2.45,1.3,64.9),(.36,.10,-.10),(1.0,1.6,.9)),      # round heavy jaw
 ((0,2.6,64.1),(0,.10,-.22),(1.5,1.6,.6)),           # under the chin
 ((0,5.0,67.0),(0,-.42,.06),(.65,.8,.55)),           # shorter nose
 ((.50,4.3,67.0),(.20,.04,0),(.40,.6,.42)),          # broad nostrils
 ((.32,4.3,67.9),(.09,.0,0),(.3,.6,.6)),             # and bridge
 ((1.5,3.5,69.35),(0,.12,-.20),(1.1,.8,.38)),        # low heavy brow
 ((2.1,3.0,68.45),(0,.02,-.10),(.5,.8,.4)),          # outer corners of the eyes down
 ((1.5,3.2,67.75),(0,.12,.06),(.8,.8,.35)),
 ((1.12,3.6,65.72),(.10,-.03,.17),(.34,.6,.26)),       # corners of the mouth up
 ((2.0,2.9,66.9),(.10,.16,.05),(.7,.8,.6))]          # full under the eyes
def field(p):
    p=np.atleast_2d(p).astype('f8'); d=np.zeros_like(p); s=np.where(p[:,0]<0,-1.,1.); a=np.abs(p[:,0])
    top=st(63.2,64.6,p[:,2])*(1-st(70.5,73,p[:,2])*.6); d[:,0]+=p[:,0]*.055*top
    for (x,y,z),(u,v,w),(i,j,k) in PUSH:
        g=np.exp(-((a-x)/i)**2-((p[:,1]-y)/j)**2-((p[:,2]-z)/k)**2)*st(62.9,63.7,p[:,2])
        d[:,0]+=s*u*g*np.clip(a/.15,0,1); d[:,1]+=v*g; d[:,2]+=w*g
    # eyes half shut: the lids drawn toward a line a little below the middle, the upper one most
    e=np.exp(-((a-1.5)/.95)**4-((p[:,2]-68.45)/.75)**4)*(p[:,1]>1.8); h=p[:,2]-68.33; d[:,2]-=e*h*np.where(h>0,.44,.18); d[:,1]+=.05*e
    return d
def smooth_normals(p,f):
    key=np.unique(np.round(p*500).astype(int),axis=0,return_inverse=True)[1].ravel(); n=np.cross(p[f[:,1]]-p[f[:,0]],p[f[:,2]]-p[f[:,0]]); acc=np.zeros((key.max()+1,3))
    for j in range(3): np.add.at(acc,key[f[:,j]],n)
    n=acc[key]; return n/np.maximum(np.linalg.norm(n,axis=1,keepdims=True),1e-9)
new={}
for k in('head_skin','eyebrows','mouth','goatee','hair','eyes'):
    g=geo[k]; p=g['p'].copy(); q=p.copy()
    if k=='eyes':
        for s in(-1,1): m=np.sign(p[:,0])==s; c=np.array([[1.49*s,2.49,68.41]]); q[m]+=[field(c)[0,0],0,-.03]
    elif k=='hair': q+=field(p)*np.array([1,.6,.3])*st(62,66,p[:,2])[:,None]
    else: q+=field(p)
    if k=='eyebrows': # thin, level and close to the eyes
        a=np.abs(q[:,0]); fit=np.polyfit(a,q[:,2],2); mid=np.polyval(fit,a); lvl=69.20-.02*(a-1.5)-.13*(a-1.5)**2; q[:,2]=lvl+np.clip((q[:,2]-mid)*.5,-.10,.10)
        # keep them on the skin
    if k=='goatee': # longer, a little narrower at the tip
        t=np.clip(64.2-q[:,2],0,None); q[:,2]-=t*.55; q[:,0]*=1-.05*np.clip(t,0,3); q[:,1]-=t*.10
    old=smooth_normals(p,g['f']); nn=g['n']+smooth_normals(q,g['f'])-old; g['n']=nn/np.maximum(np.linalg.norm(nn,axis=1,keepdims=True),1e-9); g['p']=q; new[k]=(p,q)
print({k:round(float(np.linalg.norm(b-a,axis=1).max()),2) for k,(a,b) in new.items()})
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
# skin: warmer, to go with the arms, then the beard's shadow along the jaw
im=raw['head_skin'][...,:3].astype('f8'); P=lay(geo['head_skin'],new['head_skin'][0],*im.shape[:2]); x,y,z=np.abs(P[...,0]),P[...,1],P[...,2]
bp=lay(geo['body_skin'],geo['body_skin']['p'],*raw['body_skin'].shape[:2]); chest=(abs(bp[...,0])<3)&(bp[...,2]>58.5)&(bp[...,2]<62)&(bp[...,1]>-1)
want=np.median(raw['body_skin'][...,:3][chest],0); have=np.median(im[(z>62.5)&(z<72)&(y>-1)],0); print('neck',want,'face',have); im=im*(want/have)**.9; red=np.exp(-((x-2.1)/.8)**2-((z-67)/.7)**2)*(y>1); im*=1-red[...,None]*np.array([0,.05,.05])
line=65.0+.55*np.clip(x-1.0,0,3)+.9*st(2.4,3.3,x); beard=(1-st(-.75,.55,z-line))*st(-.8,.6,y)*st(63.0,63.6,z); lip=np.exp(-((x)/1.2)**4-((z-66.35)/.22)**2)*(y>3)
burn=st(2.7,3.1,x)*st(65,65.6,z)*(1-st(68.2,69,z))*np.exp(-((y-.9)/.7)**2)
b=np.clip(beard*.78+lip*.35+burn*.6,0,.85)*np.clip(.92+.13*r.standard_normal(z.shape),.6,1.15); im=im*(1-b[...,None])+np.array([38,27,22])*b[...,None]; put('head_skin',im)
# goatee: near black on the chin, red below
im=raw['goatee'][...,:3].astype('f8'); L=im.mean(-1); L=L/np.percentile(L,95); P=lay(geo['goatee'],new['goatee'][1],*L.shape); t=(1-st(62.0,63.5,P[...,2]+.25*G(r.standard_normal(L.shape),1.5)/.19*.5))[...,None]
put('goatee',255*np.clip(L,0,1.2)[...,None]*(np.array([.20,.135,.11])*(1-t)+np.array([.50,.06,.075])*t))
# hair: near black brown, with the ripple of tight curls
im=raw['hair'][...,:3].astype('f8'); L=im.mean(-1); L=L/np.percentile(L,95); P=lay(geo['hair'],new['hair'][1],*L.shape); ph=G(r.standard_normal(L.shape),3); ph/=ph.std(); wob=.16*np.sin(P[...,2]*3.6+ph*.9)
ang=np.arctan2(P[...,0],-P[...,1]-1.0)*6; rip=.6*np.sin((ang+wob*3)*7+ph*1.6)+.5*np.sin((ang-wob*4)*13+ph*2.3)+.35*r.standard_normal(L.shape); put('hair',255*np.clip(L*(.88+.20*rip),.12,1.35)[...,None]*np.array([.225,.150,.115]))
im=raw['eyebrows'][...,:3].astype('f8'); put('eyebrows',im*1.5+np.array([38,27,21]))
im=raw['eyes'][...,:3].astype('f8'); h,w=im.shape[:2]; Y,X=np.mgrid[:h,:w]; rr=np.hypot(X-w*.484,Y-h*.488)/w; iris=(1-st(.125,.145,rr))[...,None]; put('eyes',im*(1-iris)*.93+iris*im*np.array([.50,.40,.26]))
pickle.dump((geo,pics,bones),open(D+'char.pkl','wb'))
