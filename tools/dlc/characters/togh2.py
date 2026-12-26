"""A character as a GH2 character on Clive Winston's rig, moving as Clive does: model.milo, menu.milo and the moves of an outfit in a DLC pack"""
import sys,struct,numpy as np
from fit import *
import m28
from opened import opened
from milo import ps,pu
from PIL import Image
DONOR='classic'
SIZE,OPEN,P_=look.SIZE,look.OPEN,look.PREFIX
def pieces(g):
    """a mesh in meshes of four bones at the most: [(verts, faces, bones)]"""
    p,n,uv,F=g['p'],g['n'],g['uv'],g['f']; W=[dict(d) for d in g['W']]
    c=np.cross(p[F[:,1]]-p[F[:,0]],p[F[:,2]]-p[F[:,0]]); F=F[(c**2).sum(1)>1e-12]; c=np.cross(p[F[:,1]]-p[F[:,0]],p[F[:,2]]-p[F[:,0]]); out_=((n[F].sum(1)*c).sum(1)>0).mean()
    if out_<.5: F=F[:,[0,2,1]]
    T=[list(map(int,t)) for t in F]; bs=lambda t:frozenset(set().union(*(W[i] for i in t))); cut=0
    for t in T: # five bones or more over one triangle: the least of them goes
        s=bs(t)
        while len(s)>4:
            k=min(s,key=lambda b:sum(W[i].get(b,0) for i in t)); cut=max(cut,max(W[i].get(k,0) for i in t))
            for i in t:
                if k in W[i] and len(W[i])>1: del W[i][k]; z=sum(W[i].values()); W[i]={a:v/z for a,v in W[i].items()}
                elif k in W[i]: W[i]={max(s-{k},key=lambda b:sum(W[j].get(b,0) for j in t)):1.}
            s=bs(t)
    left=[(bs(t),t) for t in T]; out=[]
    while left:
        count={}
        for s,_ in left: count[s]=count.get(s,0)+1
        use=set(max(count,key=lambda s:count[s]))
        while len(use)<4:
            best=max((s for s in count if len(s|use)<=4 and not s<=use),key=lambda s:sum(c for q,c in count.items() if q<=(s|use)),default=None)
            if best is None: break
            use|=best
        take=[t for s,t in left if s<=use]; left=[(s,t) for s,t in left if not s<=use]; b_=sorted(use); ids=sorted(set(sum(take,[]))); at={v:k for k,v in enumerate(ids)}
        v=np.zeros((len(ids),12),'f4'); v[:,:3]=p[ids]; v[:,3:6]=n[ids]; v[:,10:]=uv[ids]
        for k,i in enumerate(ids):
            for b,q in W[i].items(): v[k,6+b_.index(b)]=q
        out.append((v,np.array([[at[i] for i in t] for t in take]),b_))
    return out,round(float(out_),2),round(cut,2)
def strips(f,groups):
    '''each triangle a strip of its own: where each ends (four bytes each), then the points'''
    out=b'';a=0
    for g in groups: q=f[a:a+g]; a+=g; out+=pu(g)+pu(3*g)+b''.join(pu(3*i) for i in range(1,g+1))+q.astype('<u2').tobytes()
    return out
def mesh(v,f,bs,B,mat,own,parent,order=0.,place=None):
    """place: (local, world) of one that hangs from a bone, with no skin"""
    groups=[64]*(len(f)//64)+([len(f)%64] if len(f)%64 else []); c=(v[:,:3].min(0)+v[:,:3].max(0))/2; rad=float(np.linalg.norm(v[:,:3]-c,axis=1).max())*1.5
    I=np.r_[np.eye(3),np.zeros((1,3))]; l,w=place or (I,I); m=lambda a:np.asarray(a).astype('<f4').tobytes()
    if bs: nb=(bs+['']*4)[:4]; bones=b''.join(ps(b) for b in nb)+b''.join(m(rig.inv(B[b][2]) if b else I) for b in nb)
    else: bones=ps('')
    return (pu(28)+bytes(9)+pu(9)+m(l)+m(w)+pu(0)+ps('')+b'\0'+ps(parent)+pu(3)+b'\1'+struct.pack('<5f',*c,rad,order)+ps(mat)+ps(own)+pu(0)+pu(1)+b'\0'
        +pu(len(v))+v.astype('<f4').tobytes()+pu(len(f))+f.astype('<u2').tobytes()+pu(len(groups))+bytes(groups)+bones+strips(f,groups))
def picture(like,rgba,size,name):
    im=Image.fromarray(rgba[...,:3]).resize(size,Image.LANCZOS) if rgba.shape[1::-1]!=size else Image.fromarray(rgba[...,:3])
    q=im.quantize(256,method=Image.Quantize.MEDIANCUT,dither=Image.Dither.NONE); p=np.array((q.getpalette()+[0]*768)[:768],'u1').reshape(-1,3); P=np.c_[p,np.full(256,128,'u1')]; Z=P.copy()
    for k in range(0,256,32): Z[k+8:k+16]=P[k+16:k+24]; Z[k+16:k+24]=P[k+8:k+16]
    r=milo.R(like); r.take(25); r.str(); tail=like[r.o:r.o+9]; r.o+=9; head=bytearray(like[r.o:r.o+32]); w,h=size; head[1]=8; struct.pack_into('<HHH',head,7,w,h,w)
    return like[:13]+struct.pack('<3I',w,h,8)+ps(name+'.png')+tail+bytes(head)+Z.tobytes()+np.array(q).astype('u1').tobytes()
def material(b,tex,both):
    i=b.index(b'.tex'); s=next(q for q in range(i,0,-1) if struct.unpack_from('<I',b,q-4)[0]==i+4-q); e=i+4; assert b[e:e+6]==b'\0\0\0\0\0\1'
    return b[:s-4]+ps(tex)+b[e:e+5]+bytes([0 if both else 1])+b[e+6:]
def hung(b,B0,B):
    """CharHair with each strand moved to where its bone now is"""
    r=milo.R(b); assert r.u32()==2; r.take(9+24); b=bytearray(b)
    for _ in range(r.u32()):
        root=r.str(); r.f(); d=B[root][2][3]-B0[root][2][3]
        for _ in range(r.u32()): o=r.o; q=np.array(r.f(3))+d; struct.pack_into('<3f',b,o,*q); r.str(); r.f(); r.u32(); r.str(); r.f(2)
        r.take(72)
    assert r.o==len(b)-1; return bytes(b)
def with_local(b,cls,l,w):
    o=17 if cls=='Mesh' else 13; return b[:o]+l.astype('<f4').tobytes()+w.astype('<f4').tobytes()+b[o+96:]
def group(b,names):
    o=163; k,=struct.unpack_from('<I',b,o); assert 0<k<200; r=milo.R(b,o+4); had=[r.str() for _ in range(k)]; return b[:o]+pu(len(names))+b''.join(map(ps,names))+b[r.o:],had
def fringe(x,menu):
    '''Axel's two front hair bones and what swings them, for a donor with none'''
    if any(n=='bone_bangL.mesh' for _,n in x.entries): return
    a=milo.parse(gh2.read('char/metal1/og/gen/metal1'+('_ui' if menu else '')+'.milo_ps2',own=True))
    for (c,n),b in zip(a.entries,a.bodies):
        if n in('bone_bangL.mesh','bone_bangR.mesh','bangs.hair'): print('  brought in',c,n,len(b)); x.entries.append((c,n)); x.bodies.append(b)
def model(src,name,out):
    x=opened(gh2.read(src,own=True)); fringe(x,src.endswith('_ui.milo_ps2')); B0=rig.bones(x); geo,pics,B=fit(x); by=dict(zip([n for _,n in x.entries],x.bodies))
    d=milo.Dir(); d.version=24; d.cls,d.name,d.hash=x.cls,name,x.hash; d.entries=[];d.bodies=[]; eyes=('eye-L.mesh','eye-R.mesh')
    def named(b):
        for a,z in [(DONOR,name)]+[(f'../../anims/{DONOR}_{k}.milo',f'../../anims/{name}_{k}.milo') for k in('main','ui','fret','strum')]+[(f'../../anims/{DONOR}_viseme.milo',f'../../../{DONOR}/anims/{DONOR}_viseme.milo')]: b=b.replace(ps(a),ps(z))
        return b
    d.root=named(x.root); put=lambda c,n,b:(d.entries.append((c,n)),d.bodies.append(b)); add=lambda c,n,b:put(c,n,named(b))
    new=[];shadow=[];tris=0
    for key,g in geo.items():
        mat=f'{P_}_{key}.mat'
        if key=='eyes': # each on its own, to look about
            top_=np.array([max(w,key=w.get) for w in g['W']]); print('  eyes on',sorted(set(top_)))
            for e in eyes:
                F=np.array([t for t in g['f'] if all(top_[i]==e for i in t)]); ids=np.unique(F); at=np.zeros(len(g['p']),int); at[ids]=range(len(ids)); w=B[e][2]; i=rig.inv(w); v=np.zeros((len(ids),12),'f4')
                v[:,:3]=g['p'][ids]@i[:3]+i[3]; v[:,3:6]=g['n'][ids]@i[:3]; v[:,6]=0; v[:,10:]=g['uv'][ids]; f=at[F]; c=np.cross(v[f[:,1],:3]-v[f[:,0],:3],v[f[:,2],:3]-v[f[:,0],:3])
                if ((v[f,3:6].sum(1)*c).sum(1)>0).mean()<.5: f=f[:,[0,2,1]]
                new.append((e,mesh(v,f,[],B,mat,e,'bone_head.mesh',0.,(B[e][1],w)))); tris+=len(f)
            rest=[t for t in g['f'] if len({top_[i] for i in t})>1 or top_[t[0]] not in eyes]; print('  of the eyes left over',len(rest)); continue
        P,o,cut=pieces(g); print('  ',key,'meshes',len(P),'facing out',o,'most weight dropped',cut)
        for k,(v,f,bs) in enumerate(P):
            n=f'{P_}_{key}.{k}.mesh'; new.append((n,mesh(v,f,bs,B,mat,n,name))); tris+=len(f)
            if key in('mouth','eyebrows'): continue
            cell=np.round(v[:,:3]/2.2).astype(int); u,first,inv=np.unique(np.c_[cell,v[:,6:10].argmax(1)],axis=0,return_index=True,return_inverse=True); q=inv.reshape(-1)[f]; q=q[(q[:,0]!=q[:,1])&(q[:,1]!=q[:,2])&(q[:,0]!=q[:,2])]
            if len(q): n=f'{P_}_shadow.{k}.{key}.mesh'; shadow.append((n,mesh(v[first],q,bs,B,'shadow.mat',n,name),len(q)))
    gone={n for c,n in x.entries if c=='Mesh' and not n.startswith(('bone_','spot_'))}|{n for c,n in x.entries if c=='Tex' or c=='Mat' and n!='shadow.mat'}
    for (c,n),b in zip(x.entries,x.bodies):
        if n in gone: continue
        if c in('Trans','Mesh') and n in B: b=with_local(b,c,B[n][1],B[n][2])
        if c=='CharHair': b=hung(b,B0,B)
        if c=='Group': b,had=group(b,[q[0] for q in (shadow if 'shadow' in n else new)]); print('  group',n,len(had))
        for g_ in gone-set(eyes): assert ps(g_) not in b,(n,g_)
        add(c,n,b)
    for key,s in SIZE.items(): put('Tex',f'{P_}_{key}.tex',picture(by['classic1_torso.tex'],pics[key],s,f'{P_}_{key}')); put('Mat',f'{P_}_{key}.mat',material(by['classic1_torso.mat'],f'{P_}_{key}.tex',key in OPEN))
    for n,b,*_ in new+shadow: put('Mesh',n,b)
    assert len({n for _,n in d.entries})==len(d.entries)
    b=milo.write(d); open(out,'wb').write(b); print(name,len(b)>>10,'KB (donor',sum(map(len,x.bodies))>>10,'),',len(new),'meshes',tris,'triangles, shadow',sum(q[2] for q in shadow))
if __name__=='__main__':
    at=PACK; os.makedirs(at,exist_ok=True); name=look.PREFIX+'_'+look.OUTFIT
    for s,n in((DONOR,'model'),(DONOR+'_ui','menu')): model(f'char/{DONOR}/og/gen/{s}.milo_ps2',name,at+n+'.milo')
    for s,n in(('main','moves'),('ui','moves_menu'),('fret','moves_fret'),('strum','moves_strum')): open(at+n+'.milo','wb').write(gh2.read(f'char/{DONOR}/anims/gen/{DONOR}_{s}.milo_ps2',own=True))
