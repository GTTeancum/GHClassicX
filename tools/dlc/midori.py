"""Guitar Hero 3's Midori as a GH2 character on Judy Nails's frame, with her own moves.
midori.py [testpack_midori1 | testpack_midori2]: which outfit, by what it is called."""
import os,sys;HERE=os.path.dirname(os.path.abspath(__file__)).replace("\\","/")+"/";WORK=os.environ["DLC_WORK"].replace("\\","/").rstrip("/")+"/" # the folder with what was taken off the discs, and where what is made goes
import sys,itertools,struct,os;T=WORK;sys.path.insert(0,HERE)
import numpy as np,ngc,gh2,milo,m28,rig,clips
from PIL import Image
from milo import ps,pu
S=39.37; A=np.array([[-1,0,0],[0,0,1],[0,1,0.]]) # metres, y up, facing +z -> inches, z up, facing +y
REST=ngc.skeleton(open(T+'mid_gh3_guitarist_midori.ske.ps2','rb').read()); NAME=REST[0]; IX={n:i for i,n in enumerate(NAME)}
def world(w): return np.r_[w[:3]@A,(w[3:]@A)*S]
BIND=[world(np.linalg.inv(m)[:,:3]) for m in REST[4]]
PAIR={'pelvis':'Pelvis','spine1':'Stomach_Lower','spine2':'Stomach_Upper','spine3':'Chest','neck':'Neck','head':'Head'}
for s in 'LR':
    PAIR.update({f'{s}-clavicle':f'Collar_{s}',f'{s}-upperArm':f'Bicep_{s}',f'{s}-foreArm':f'Forearm_{s}',f'{s}-hand':f'Palm_{s}',f'{s}-thigh':f'Thigh_{s}',f'{s}-knee':f'Knee_{s}',f'{s}-ankle':f'Ankle_{s}',f'{s}-toe':f'Toe_{s}'})
    for a,b in (('index','Index'),('middlefinger','Middle'),('ringfinger','Ring'),('pinky','Pinkey'),('thumb','Thumb')):
        for i,q in enumerate(('Base','Mid','Top')):
            if f'Bone_Hand_{b}_{q}_{s}' in IX: PAIR[f'{s}-{a}{i+1:02}']=f'Hand_{b}_{q}_{s}'
PAIR={f'bone_{a}.mesh':IX['Bone_'+b] for a,b in PAIR.items()}
TWENTYFOUR=[]
for p in itertools.permutations(range(3)):
    for s in itertools.product((1,-1),repeat=3):
        m=np.zeros((3,3)); m[range(3),p]=s
        if np.linalg.det(m)>0: TWENTYFOUR.append(m)
def frame(donor):
    """GH2's bones where Midori's joints are: name -> (parent, local, world)"""
    D=rig.bones(donor); W={}
    for n,i in PAIR.items():
        if n not in D: continue
        r=max((m@BIND[i][:3] for m in TWENTYFOUR),key=lambda q:np.trace(q@D[n][2][:3].T))
        if 'ankle' in n or 'toe' in n: # her heels are the shoe's: stood flat as GH2's feet are, about the same hinge
            z=r[2]; x=D[n][2][0]-z*(D[n][2][0]@z); x/=np.linalg.norm(x); r=np.array([x,np.cross(z,x),z])
        W[n]=np.r_[r,BIND[i][3:]]
    W['bone_pelvis.mesh'][3]=(BIND[IX['Bone_Thigh_L']][3]+BIND[IX['Bone_Thigh_R']][3])/2
    out={}
    def get(n):
        if n in out: return out[n][2]
        p,l=D[n][:2]; up=get(p) if p in D else None
        if n in W: w=W[n]; l=rig.mul(w,rig.inv(up)) if up is not None else w
        else:
            l=l.copy()
            if n in('bone_L-foreTwist1.mesh','bone_R-foreTwist1.mesh'): l=rig.mul(get(n.replace('foreTwist1','foreArm')),rig.inv(up))
            elif 'upperTwist1' in n: l=rig.mul(get(n.replace('upperTwist1','upperArm')),rig.inv(up))
            elif 'foreTwist2' in n: s=n[5]; l[3]*=np.linalg.norm(get(f'bone_{s}-hand.mesh')[3]-get(f'bone_{s}-foreArm.mesh')[3])/np.linalg.norm(D[f'bone_{s}-hand.mesh'][2][3]-D[f'bone_{s}-foreArm.mesh'][2][3])
            elif 'upperTwist2' in n: s=n[5]; l[3]*=np.linalg.norm(get(f'bone_{s}-foreArm.mesh')[3]-get(f'bone_{s}-upperArm.mesh')[3])/np.linalg.norm(D[f'bone_{s}-foreArm.mesh'][2][3]-D[f'bone_{s}-upperArm.mesh'][2][3])
            elif n in('bone_hair-L.mesh','bone_hair-R.mesh') and HAIR:
                w=np.r_[D[n][2][:3],BIND[IX['Bone_ACC_01' if '-L' in n else 'Bone_ACC_04']][3:]]; l=rig.mul(w,rig.inv(up))
            w=rig.mul(l,up) if up is not None else l
        out[n]=(p,l,w); return w
    for n in D: get(n)
    return out
HAIR=True
def bone_of(i):
    n=NAME[i]; inv={v:k for k,v in PAIR.items()}
    if i in inv: return inv[i]
    if HAIR and n in('Bone_ACC_01','Bone_ACC_04'): return 'bone_hair-L.mesh' if n=='Bone_ACC_01' else 'bone_hair-R.mesh'
    if n=='Bone_Acc_15': return 'bone_spine3.mesh'
    while i not in inv: i=REST[1][i]
    return inv[i]
def with_local(b,cls,l,w):
    """a Trans or a Mesh with another place"""
    o=17 if cls=='Mesh' else 13; assert struct.unpack_from('<I',b,o-4 if cls=='Mesh' else 0)[0]==9,cls
    return b[:o]+l.astype('<f4').tobytes()+w.astype('<f4').tobytes()+b[o+96:]
def in_green(uv,T):
    """The second outfit's green hair kept to its own part of the picture: it ran on into the teeth beside it"""
    q=uv*512; hair=np.zeros(len(uv),bool)
    for t in T:
        u,v=q[t].T
        if u.min()>251 and u.min()<350 and u.max()<383 and v.max()<66: hair[t]=True
    q[hair]=q[hair].clip((252.6,2.6),(352.4,64.4)); return q/512
def pieces(ms,B,green=False):
    """her triangles in meshes of four bones at the most: [(verts, faces, bones, part)]"""
    out=[]
    for part,m in enumerate(ms):
        p=np.array(m['p'])@A*S; n=np.array(m['n'])@A; n/=np.maximum(np.linalg.norm(n,axis=1,keepdims=True),1e-6); uv=np.array(m['uv']); W=[]
        if green: uv=in_green(uv,m['t'])
        for b,w in zip(m['b'],m['w']):
            d={}
            for i,q in zip(b,w):
                if q>0: d[bone_of(i)]=d.get(bone_of(i),0)+q
            W.append(d)
        T=[]
        for t in m['t']: # a strip turns over at every other triangle: her normals say which way out is
            a,b,c=p[t]; g=np.cross(b-a,c-a); s=(n[t].sum(0)@g)*WIND
            if g@g>1e-12: T.append(t if s>0 else [t[0],t[2],t[1]])
        left=[(frozenset(set().union(*(W[i] for i in t))),t) for t in T]; 
        for q in range(len(left)): # five bones or more over one triangle: the least of them goes
            s,t=left[q]
            while len(s)>4:
                k=min(s,key=lambda b:sum(W[i].get(b,0) for i in t))
                for i in t:
                    if k in W[i] and len(W[i])>1: del W[i][k]; z=sum(W[i].values()); W[i]={a:v/z for a,v in W[i].items()}
                    elif k in W[i]: W[i]={max(s-{k},key=lambda b:sum(W[j].get(b,0) for j in t)):1.}
                s=frozenset(set().union(*(W[i] for i in t)))
        left=[(frozenset(set().union(*(W[i] for i in t))),t) for _,t in left]
        while left:
            count={}
            for s,_ in left: count[s]=count.get(s,0)+1
            use=set(max(count,key=lambda s:(len(s)*0+count[s])))
            while len(use)<4: # what takes in the most more triangles
                best=max((s for s in count if len(s|use)<=4 and not s<=use),key=lambda s:sum(c for q,c in count.items() if q<=(s|use)),default=None)
                if best is None: break
                use|=best
            take=[t for s,t in left if s<=use]; left=[(s,t) for s,t in left if not s<=use]; bs=sorted(use); ids=sorted(set(sum(take,[]))); at={v:k for k,v in enumerate(ids)}
            v=np.zeros((len(ids),12),'f4'); v[:,:3]=p[ids]; v[:,3:6]=n[ids]; v[:,10:]=uv[ids]
            for k,i in enumerate(ids):
                for b,q in W[i].items(): v[k,6+bs.index(b)]=q
            out.append((v,np.array([[at[i] for i in t] for t in take]),bs,part))
    return out
WIND=1
def mesh(v,f,bs,B,mat,own,parent,order=0.,show=1):
    groups=[64]*(len(f)//64)+([len(f)%64] if len(f)%64 else []); c=(v[:,:3].min(0)+v[:,:3].max(0))/2; rad=float(np.linalg.norm(v[:,:3]-c,axis=1).max())*1.5; s=b'';a=0
    for g in groups: q=f[a:a+g]; a+=g; s+=pu(g)+pu(3*g)+b''.join(pu(3*i) for i in range(1,g+1))+q.astype('<u2').tobytes()
    I=np.array([1,0,0,0,1,0,0,0,1,0,0,0],'<f4').tobytes(); nb=(bs+['']*4)[:4]
    bones=b''.join(ps(b) for b in nb)+b''.join((rig.inv(B[b][2]) if b else np.r_[np.eye(3),np.zeros((1,3))]).astype('<f4').tobytes() for b in nb)
    return (pu(28)+bytes(9)+pu(9)+I+I+pu(0)+ps('')+b'\0'+ps(parent)+pu(3)+bytes([show])+struct.pack('<5f',*c,rad,order)+ps(mat)+ps(own)+pu(0)+pu(1)+b'\0'
        +pu(len(v))+v.astype('<f4').tobytes()+pu(len(f))+f.astype('<u2').tobytes()+pu(len(groups))+bytes(groups)+bones+s)
def picture(like,which):
    d=open(T+f'gh3keep/models+guitarists+midori_{which}.tex.ps2','rb').read(); pal=d[0x1d0:0x5d0]; px=d[0x5d0:0x5d0+262144]; r=milo.R(like); r.take(25); r.str(); tail=like[r.o:r.o+9]; r.o+=9; head=bytearray(like[r.o:r.o+32]); head[1]=8; struct.pack_into('<HHH',head,7,512,512,512)
    if not SWIZZLED:
        p=[pal[4*i:4*i+4] for i in range(256)]
        for k in range(0,256,32): p[k+8:k+16],p[k+16:k+24]=p[k+16:k+24],p[k+8:k+16]
        pal=b''.join(p)
    if which!='1': pal,px=edged(pal,px)
    return like[:13]+struct.pack('<3I',512,512,8)+ps(f'midori_{which}.png')+tail+bytes(head)+pal+px
SWIZZLED=True
def edged(pal,px):
    """Each dot all there or not at all, and the clear ones in the nearest hair's colour. The game drops only what is
    nearly clear: a faint dot hides the lock behind it, and shows what is behind them both."""
    from scipy.ndimage import distance_transform_edt
    q=np.frombuffer(pal,'u1').reshape(256,4).copy(); o=np.arange(256)
    if SWIZZLED:
        for k in range(0,256,32): o[k+8:k+16],o[k+16:k+24]=np.arange(k+16,k+24),np.arange(k+8,k+16)
    c=q[o]; a=np.frombuffer(px,'u1').reshape(512,512).copy(); full=int(c[:,3].max()); solid=c[:,3]>=full/2
    clear=~solid[a]; spare=np.flatnonzero(~solid); assert len(spare),'no clear colours'
    at=distance_transform_edt(clear,return_distances=False,return_indices=True); near=c[a[tuple(at)]][clear][:,:3].astype(float) # what each clear dot is beside
    mid=near[np.linspace(0,len(near)-1,len(spare)).astype(int)]
    for _ in range(12):
        w=((near[:,None]-mid[None])**2).sum(2).argmin(1); mid=np.array([near[w==k].mean(0) if (w==k).any() else mid[k] for k in range(len(mid))])
    c[solid,3]=full; c[spare,:3]=mid.round(); c[spare,3]=0; a[clear]=spare[((near[:,None]-mid[None])**2).sum(2).argmin(1)]
    q[o]=c; print('  hair edges: clear dots',int(clear.sum()),'in',len(spare),'colours'); return q.tobytes(),a.tobytes()
def model(src,name,out):
    x=milo.parse(gh2.read(src,own=True)); B=frame(x); which=name[-1]; ms=ngc.skin(open(T+f'gh3keep/models+guitarists+midori_{which}.skin.ps2','rb').read()); locks=(1,) if which=='1' else (1,2,3,4,5); specks=(2,) if which=='1' else (); P=pieces(ms,B,which!='1')
    d=milo.Dir(); d.version=24; d.cls,d.name,d.hash,d.root=x.cls,name,x.hash,x.root; d.entries=[];d.bodies=[]
    def named(b):
        '''the donor's own name and her clip sets' as this outfit's'''
        for a,z in [('alterna1',name)]+[(f'../../anims/alterna1_{k}.milo',f'../../anims/{name}_{k}.milo') for k in('main','ui','fret','strum')]+[('../../anims/alterna1_viseme.milo','../../../alterna1/anims/alterna1_viseme.milo')]: b=b.replace(ps(a),ps(z))
        return b
    d.root=named(d.root); add=lambda c,n,b:(d.entries.append((c,n)),d.bodies.append(named(b))); body=dict(zip([n for _,n in x.entries],x.bodies)); old=[];shadow=[]
    texes=[n for c,n in x.entries if c=='Tex']; hair=next(n for c,n in x.entries if c=='Mat' and n=='hair.mat'); torso='torso.mat'
    new=[];
    for k,(v,f,bs,part) in enumerate(P):
        new.append((f'midori.{k}.mesh',mesh(v,f,bs,B,'midori_hair.mat' if part in locks else 'midori.mat',f'midori.{k}.mesh','' if 0 else name,1.+(part-1)*.1 if part in locks else 0.)))
    # her shadow: the same, with near points as one
    solid=[q for q in P if q[3] not in specks]; ns=[]
    for k,(v,f,bs,_) in enumerate(solid):
        cell=np.round(v[:,:3]/2.2).astype(int); key=np.c_[cell,v[:,6:10].argmax(1)]; u,first,inv=np.unique(key,axis=0,return_index=True,return_inverse=True); g=inv.reshape(-1)[f]
        g=g[(g[:,0]!=g[:,1])&(g[:,1]!=g[:,2])&(g[:,0]!=g[:,2])]
        if len(g): ns.append((f'midori_shadow.{k}.mesh',mesh(v[first],g,bs,B,'shadow.mat',f'midori_shadow.{k}.mesh',name))); shadow.append(len(g))
    gone=set(); eyes=('L-eye.mesh','R-eye.mesh')
    for c,n in x.entries:
        if c=='Mesh' and not n.startswith(('bone_','spot_')) and n not in eyes: gone.add(n)
    def group(b,names):
        o=163; k,=struct.unpack_from('<I',b,o); r=milo.R(b,o+4); had=[r.str() for _ in range(k)]; return b[:o]+pu(len(names))+b''.join(map(ps,names))+b[r.o:],had
    for (c,n),b in zip(x.entries,x.bodies):
        if n in gone or c=='Tex' and n!=texes[0] or c=='Mat' and n not in('shadow.mat',hair,torso,'eyes.mat'): continue
        if c in('Trans','Mesh') and n in B:
            if n in eyes: q=m28.read(b); r=milo.R(b); r.take(113); r.u32(); r.str(); r.u8(); r.str(); r.u32(); b=b[:r.o]+b'\0'+b[r.o+1:]
            else: b=with_local(b,c,B[n][1],B[n][2])
        if c=='Tex': n,b='midori.tex',picture(b,which)
        if c=='Mat' and n!='shadow.mat':
            i=b.index(b'.tex'); s=next(q for q in range(i,0,-1) if struct.unpack_from('<I',b,q-4)[0]==i+4-q); b=b[:s-4]+ps('midori.tex')+b[i+4:]
            n={hair:'midori_hair.mat',torso:'midori.mat'}.get(n,n)
            if n=='midori_hair.mat' and which!='1': b=b[:13]+struct.pack('<I',1)+b[17:39]+b'\1'+b[40:] # cut out by its alpha and never blended: the clear ends of one lock would hide the next
        if c=='Group':
            names=[q for q,_ in (ns if n=='shadow' or 'shadow' in n else new)]; b,had=group(b,names); print('  group',n,len(had),'->',len(names),[h for h in had if h not in gone])
        add(c,n,b)
    for n,b in new+ns: add('Mesh',n,b)
    b=milo.write(d); open(out,'wb').write(b); print(name,len(b)>>10,'KB,',len(new),'meshes',sum(len(f) for _,f,_,_ in P),'triangles, shadow',sum(shadow)); return d,B
if __name__=='__main__':
    name=sys.argv[1] if len(sys.argv)>1 else 'testpack_midori1'; O=T+f'pack/characters/{name.split("_")[-1]}/'; os.makedirs(O,exist_ok=True)
    for s,n in (('alterna1','model'),('alterna1_ui','menu')): model(f'char/alterna1/og/gen/{s}.milo_ps2',name,O+f'{n}.milo')
