# his hat: black, flat brim, flat crown, silver conchos all round the band; and the same on his belt
import math
from PIL import Image,ImageDraw,ImageFilter
def concho(px):
    k=8; im=Image.new('RGBA',(px*k,px*k),(0,0,0,0)); d=ImageDraw.Draw(im); c=px*k/2
    for r,col in((.49,(40,40,44)),(.46,(196,200,206)),(.36,(92,95,102)),(.33,(214,218,222)),(.13,(70,72,78)),(.09,(238,240,242))): d.ellipse([c-2*c*r,c-2*c*r,c+2*c*r,c+2*c*r],fill=col+(255,))
    for i in range(12):
        a=i*math.pi/6; d.line([c+c*.34*math.cos(a),c+c*.34*math.sin(a),c+c*.62*math.cos(a),c+c*.62*math.sin(a)],fill=(120,124,132,255),width=k)
    for i in range(24):
        a=i*math.pi/12; q=c*.83; d.ellipse([c+q*math.cos(a)-k*.6,c+q*math.sin(a)-k*.6,c+q*math.cos(a)+k*.6,c+q*math.sin(a)+k*.6],fill=(110,114,122,255))
    return im.resize((px,px),Image.LANCZOS)
rr=np.random.default_rng(5); TW,TH=256,128; US=204 # strips, front to back; the disc beside them
felt=rr.normal(0,1.6,(TH,TW)); base=np.full((TH,TW),21.)
v=np.arange(TH); base[0:24]+=np.linspace(9,14,24)[:,None]; base[24:74]+=np.linspace(13,3,50)[:,None]; base[74:104]+=np.linspace(4,13,30)[:,None]; base[101:104]+=9; base[104:128]=11
hat=Image.fromarray(np.clip((base+felt)[...,None]*[1.,.98,1.02],0,255).astype('u1')).convert('RGBA'); d=ImageDraw.Draw(hat); d.rectangle([0,50,US,73],fill=(12,11,12,255)); d.line([0,50,US,50],fill=(58,56,56,255)); d.line([0,72,US,72],fill=(46,44,44,255))
c=concho(20); n=9
for i in range(n+1): x=round(i*US/n); hat.alpha_composite(c.crop((max(0,10-x),0,20,20)),(max(x-10,0),52)) if x<US+10 else None
big=concho(46); d.rectangle([US+4,0,255,50],fill=(150,154,160,255)); hat.alpha_composite(big,(US+5,1)); pics['hat']=np.array(hat)
SEG=22; CY=-.25; zb=69.8 # brim meets crown here
# (across, along, height, strip place)
RING=[(0,0,3.05,2),(2.4,2.75,3.03,12),(3.2,3.7,2.88,20),(3.62,4.15,2.52,28),(3.78,4.32,1.9,36),(3.86,4.42,1.12,50),(3.98,4.55,.0,73),(4.05,4.6,0,75),(5.8,6.3,.05,90),(7.6,8.0,.02,103),(7.6,8.0,-.13,105),(3.8,4.35,-.12,127)]
p=[];uv=[];f=[]
for a,b,h,t in RING:
    for i in range(SEG+1):
        g=2*math.pi*i/SEG; x,y=a*math.sin(g),b*math.cos(g); out=max(0,(math.hypot(x/7.7,y/8.1)-.58)/.42); z=zb+h+out**1.4*((.85 if x>0 else .55)*math.sin(g)**2-.12*math.cos(g)**2)
        if h>2.8: z-=.16*math.exp(-(x/1.3)**2)*(a<3) # a shallow crease
        q=np.array([x,y,z-zb]); r=math.radians(2.0); p.append([q[0],q[1]*math.cos(r)-q[2]*math.sin(r)+CY,q[1]*math.sin(r)+q[2]*math.cos(r)+zb+.05]); u=i/SEG*2; u=u if u<=1 else 2-u; uv.append([(.5+u*(US-1))/TW,(t+.5)/TH])
for j in range(len(RING)-1):
    for i in range(SEG):
        k=j*(SEG+1)+i; q=k+SEG+1
        if j: f.append([k,q,k+1])
        f.append([k+1,q,q+1])
p=np.array(p); f=np.array(f)
def normals(p,f):
    key=np.unique(np.round(p*200).astype(int),axis=0,return_inverse=True)[1].ravel(); n=np.cross(p[f[:,1]]-p[f[:,0]],p[f[:,2]]-p[f[:,0]]); o=np.zeros((key.max()+1,3))
    for j in range(3): np.add.at(o,key[f[:,j]],n)
    n=o[key]; return n/np.maximum(np.linalg.norm(n,axis=1,keepdims=True),1e-9)
m=(p[f].mean(1)-[0,CY,zb+1]); c_=np.cross(p[f[:,1]]-p[f[:,0]],p[f[:,2]]-p[f[:,0]])
if (c_*m).sum(1)[:SEG*4].mean()<0: f=f[:,[0,2,1]]
N=normals(p,f)
geo['hat']=dict(p=p,n=N,uv=np.array(uv),f=f,w=np.tile([1.,0,0,0],(len(p),1)),b=[['bone_head.mesh']*4]*len(p),c=len(p))
# belt: discs standing on the trousers' own belt
L=geo['legs']; bm=[m for k,m in load(R%('legs','leatherpants','leatherpants'))[1].items() if 'belt' in m.mat and '_LOD' not in k][0]; q=bm.v['p'].astype(float); lo,hi=q[:,2].min(),q[:,2].max(); print('belt',q.min(0).round(2),q.max(0).round(2),'uv',bm.v['uv'].min(0),bm.v['uv'].max(0))
zc=np.median(q[:,2]); side=q[abs(q[:,2]-zc)<.9]; cx,cy=0,(side[:,1].min()+side[:,1].max())/2; H=geo['hat']; NC=12; add=0
from scipy.spatial import cKDTree
T=cKDTree(L['p'])
def surface(g): # how far out the belt or the trousers stand that way, off the triangles themselves
    o=np.array([cx,cy]); dr=np.array([math.sin(g),math.cos(g)]); best=0; hz=zc
    for P_,F_ in((q,bm.f.astype(int)),):
        for t in F_:
            a,b,c=P_[t]; 
            for A,B in((a,b),(b,c),(c,a)):
                if (A[2]-zc)*(B[2]-zc)>0 and abs(A[2]-zc)>.6: continue
                M=np.array([B[:2]-A[:2],-dr]).T
                if abs(np.linalg.det(M))<1e-9: continue
                s,r=np.linalg.solve(M,o-A[:2])
                if -.01<=s<=1.01 and r>best: best=r
    return best
pp,uu,ff,ww,bb=[],[],[],[],[]
for i in range(NC):
    g=2*math.pi*(i+.0)/NC; r=surface(g); e=.02; t=np.array([math.sin(g+.12)*surface(g+.12)-math.sin(g-.12)*surface(g-.12),math.cos(g+.12)*surface(g+.12)-math.cos(g-.12)*surface(g-.12),0]); t/=np.linalg.norm(t); up=np.array([0,0,1.]); nn=np.cross(up,t); nn*=np.sign(nn@[math.sin(g),math.cos(g),0]); C=np.array([cx+math.sin(g)*r,cy+math.cos(g)*r,zc])+nn*.09
    R_=1.0 if i==0 else .78; at=len(pp); wi=T.query(C)[1]
    for k in range(9):
        a=2*math.pi*k/8; o=np.zeros(3) if k==8 else t*math.cos(a)*R_*1.0+up*math.sin(a)*R_*.92; pp.append(C+o+nn*(.16 if k==8 else 0)); uu.append([(US+28+(0 if k==8 else 23*math.cos(a)))/TW,(24+(0 if k==8 else 23*math.sin(a)))/TH]); ww.append(L['w'][wi]); bb.append(L['b'][wi])
    for k in range(8): 
        t3=[at+8,at+k,at+(k+1)%8]; ar=np.cross(pp[t3[1]]-pp[t3[0]],pp[t3[2]]-pp[t3[0]]); ff.append(t3 if ar@nn>0 else [t3[0],t3[2],t3[1]])
pp=np.array(pp); ff=np.array(ff); nb=normals(pp,ff); nh=len(H['p'])
geo['hat']=dict(p=np.r_[H['p'],pp],n=np.r_[N,nb],uv=np.r_[H['uv'],uu],f=np.r_[f,ff+nh],w=np.r_[H['w'],ww],b=H['b']+bb,c=nh+len(pp)); print('hat',nh,len(f),'belt discs',len(ff))
# shirt: black, white needlework along the opening, round the collar and the cuffs
im=pics['torso'][...,:3].astype(float); lum=im.mean(-1); lum=np.clip(lum/np.percentile(lum,80),0,1.25); T_=geo['torso']; Wp=np.round(T_['p']*200).astype(int); _,wi=np.unique(Wp,axis=0,return_inverse=True); wi=wi.ravel(); TF=T_['f']; ed={}
for t in TF:
    q=wi[t]
    if len(set(q))<3: continue
    for i in range(3): k_=tuple(sorted((q[i],q[(i+1)%3]))); ed.setdefault(k_,[]).append((t[i],t[(i+1)%3]))
rim=[(T_['p'][v[0][0]],T_['p'][v[0][1]]) for v in ed.values() if len(v)==1]; rim=[(a_,b_) for a_,b_ in rim if np.linalg.norm(a_-b_)>.05]
S_=512
def layv(g,pos,h,w):
    m=np.full((h,w,pos.shape[1]),np.nan); uv=g['uv']*[w,h]-.5
    for t in g['f']:
        a,b,c=uv[t]; x0,y0=np.floor(np.minimum(np.minimum(a,b),c)).astype(int); x1,y1=np.ceil(np.maximum(np.maximum(a,b),c)).astype(int); den=(b[1]-c[1])*(a[0]-c[0])+(c[0]-b[0])*(a[1]-c[1])
        if abs(den)<1e-9: continue
        X,Y=np.meshgrid(np.arange(x0,x1+1),np.arange(y0,y1+1)); u=((b[1]-c[1])*(X-c[0])+(c[0]-b[0])*(Y-c[1]))/den; v=((c[1]-a[1])*(X-c[0])+(a[0]-c[0])*(Y-c[1]))/den; o=1-u-v; k=(u>-.02)&(v>-.02)&(o>-.02)
        m[Y[k]%h,X[k]%w]=(u[...,None]*pos[t[0]]+v[...,None]*pos[t[1]]+o[...,None]*pos[t[2]])[k]
    from scipy.ndimage import distance_transform_edt as E
    i=E(np.isnan(m[...,0]),return_distances=False,return_indices=True); return m[i[0],i[1]]
TP=layv(T_,T_['p'],S_,S_); front=[(a_,b_) for a_,b_ in rim if max(a_[2],b_[2])>47.5 and abs(a_[0])<4.6 and not(abs(a_[0])>5)]; wrist=[(a_,b_) for a_,b_ in rim if abs(a_[0])>11]
print('rim',len(rim),'front',len(front),'wrist',len(wrist),'front z',sorted({round(float(a_[2]),1) for a_,_ in front})[::6])
def along(segs):
    '''distance to the nearest of the segments and a running length along them'''
    left=list(segs); chain=[left.pop(0)] if left else []
    while left:
        e_=chain[-1][1]; j=min(range(len(left)),key=lambda i:min(np.linalg.norm(left[i][0]-e_),np.linalg.norm(left[i][1]-e_))); a_,b_=left.pop(j); chain.append((a_,b_) if np.linalg.norm(a_-e_)<=np.linalg.norm(b_-e_) else (b_,a_))
    D_=np.full((S_,S_),1e9); L_=np.zeros((S_,S_)); run=0
    for a_,b_ in chain:
        v=b_-a_; n2=v@v; t=np.clip(((TP-a_)@v)/n2,0,1); r_=np.linalg.norm(TP-a_-t[...,None]*v,axis=-1); k=r_<D_; D_=np.where(k,r_,D_); L_=np.where(k,run+t*np.sqrt(n2),L_); run+=np.sqrt(n2)
    return D_,L_
def needle(D_,L_,wide=1.):
    '''rope at the edge, a fine line, then scrolls that curl either way with a bud between'''
    ss=lambda a,b,v:(lambda t:t*t*(3-2*t))(np.clip((v-a)/(b-a),0,1)); w=lambda d,c,h:1-ss(h*.6,h*1.4,abs(d-c))
    o=np.maximum(w(D_,.22,.17)*(.72+.28*np.sin(L_*9)),w(D_,.62,.07)); per=2.3; c=(L_%per)-per/2; y_=(D_-1.75*wide); r_=np.hypot(c,y_); th=np.arctan2(y_,c*np.where((L_//per)%2>0,1,-1)); arm=(r_/.33-th/(2*np.pi))%1
    o=np.maximum(o,(1-ss(.17,.30,np.minimum(arm,1-arm)))*(r_<.86)*(r_>.05)); c2=(L_+per/2)%per-per/2; o=np.maximum(o,1-ss(.13,.24,np.hypot(c2,D_-1.05))); o=np.maximum(o,1-ss(.10,.2,np.hypot(c2,D_-2.75*wide))); o=np.maximum(o,1-ss(.13,.22,np.hypot(c2*.8,(D_-2.2*wide)*.55)))
    return np.clip(o,0,1)
def cuff(s):
    h_,f_=bind[f'bone_{s}-hand.mesh'][3,:3],bind[f'bone_{s}-foreArm.mesh'][3,:3]; ax=(h_-f_)/np.linalg.norm(h_-f_); side=np.sign(h_[0]); q=T_['p'][np.sign(T_['p'][:,0])==side]; end=((q-f_)@ax).max(); u=np.cross(ax,[0,0,1.]); u/=np.linalg.norm(u); v=np.cross(ax,u); d=TP-f_; L_=(np.arctan2(d@v,d@u)+np.pi)*1.5; D_=np.where((np.sign(TP[...,0])==side)&(abs(TP[...,0])>6),end-d@ax,1e9); return np.abs(D_),L_*2.3*4/(3*np.pi)
n1=needle(*along(front)); n2=needle(*cuff('L')); n3=needle(*cuff('R')); _z=TP[...,2]; _D=along(front)[0]; _t=np.clip((_z-51.5)/2.,0,1); n1=n1*_t; nw=np.maximum(n1,np.maximum(n2,n3)); nw=np.asarray(Image.fromarray((nw*255).astype('u1')).resize(im.shape[1::-1],Image.BOX)).astype(float)/255
cloth_=np.array([27,25,30.])*(.45+.75*lum[...,None]); o=pics['torso'].copy(); o[...,:3]=np.clip(cloth_*(1-nw[...,None])+np.array([226,222,210.])*(.55+.45*lum[...,None])*nw[...,None],0,255); pics['torso']=o
# trousers over the boots: what they hide of the shafts goes, the rest stands inside
g=geo['feet']; q=g['p']; hem=np.percentile(geo['legs']['p'][:,2],3); print('hem',hem,'shaft top',q[:,2].max())
for s_ in(-1,1):
    m=np.sign(q[:,0])==s_; L_=geo['legs']['p']; L_=L_[(np.sign(L_[:,0])==s_)&(L_[:,2]<hem+5)]; c=(L_[:,:2].min(0)+L_[:,:2].max(0))/2; u=np.clip((q[m][:,2]-(hem-.9))/1.2,0,1)[:,None]; q[m,:2]+=(c-q[m,:2])*u*.36
g['f']=g['f'][q[g['f']][:,:,2].min(1)<hem+1.6]
