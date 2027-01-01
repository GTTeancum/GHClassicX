"""Guitar Hero 3's Judy Nails and Xavier Stone as GH2 characters, each on a skeleton of their own size. They move as GH2's own
Judy and Xavier do, by "base_character" in the pack: the game fits those moves to the new body (port/moves.c).
gh3char.py [judy] [xavier]: model.milo and menu.milo of an outfit in the pack gh3, its highway and photos."""
import os,sys,struct,numpy as np
import ngc,gh2,milo,m28,rig,midori as mi
from milo import ps,pu
T=mi.T; ID='gh3'; G3=T+'gh3new/'; A,S=mi.A,mi.S; F=lambda k:f'bone_{k}.mesh'
WHO={'judy':'alterna1','xavier':'funk1'} # whose moves, and whose file it is built in
FINGERS=('thumb','index','middlefinger','ringfinger','pinky')
CHILD={'pelvis':'spine1','spine1':'spine2','spine2':'spine3','spine3':'neck','neck':'head'}
for s in 'LR':
    CHILD.update({f'{s}-clavicle':f'{s}-upperArm',f'{s}-upperArm':f'{s}-foreArm',f'{s}-foreArm':f'{s}-hand',f'{s}-hand':f'{s}-middlefinger01',f'{s}-thigh':f'{s}-knee',f'{s}-knee':f'{s}-ankle',f'{s}-ankle':f'{s}-toe'})
    for f in FINGERS:
        for i in(1,2): CHILD[f'{s}-{f}0{i}']=f'{s}-{f}0{i+1}'
TORSO=('pelvis','spine1','spine2','spine3','neck','L-clavicle','R-clavicle')
JAW=('Bone_Jaw','Bone_Chin','Bone_Tongue','Bone_Lip_Lower_Mid','Bone_Lip_Lower_Corner_L','Bone_Lip_Lower_Corner_R')
def person(who):
    """midori.py's tables, for this one"""
    mi.HAIR=False; mi.REST=ngc.skeleton(open(G3+f'skeletons+gh3_guitarist_{who}.ske.ps2','rb').read()); mi.NAME=mi.REST[0]; mi.IX.clear(); mi.IX.update({n:i for i,n in enumerate(mi.NAME)})
    mi.BIND=[mi.world(np.linalg.inv(m)[:,:3]) for m in mi.REST[4]]; P={'pelvis':'Pelvis','spine1':'Stomach_Lower','spine2':'Stomach_Upper','spine3':'Chest','neck':'Neck','head':'Head'}
    for s in 'LR':
        P.update({f'{s}-clavicle':f'Collar_{s}',f'{s}-upperArm':f'Bicep_{s}',f'{s}-foreArm':f'Forearm_{s}',f'{s}-hand':f'Palm_{s}',f'{s}-thigh':f'Thigh_{s}',f'{s}-knee':f'Knee_{s}',f'{s}-ankle':f'Ankle_{s}',f'{s}-toe':f'Toe_{s}'})
        for a,b in zip(FINGERS,('Thumb','Index','Middle','Ring','Pinkey')):
            for i,q in enumerate(('Base','Mid','Top')):
                if f'Bone_Hand_{b}_{q}_{s}' in mi.IX: P[f'{s}-{a}{i+1:02}']=f'Hand_{b}_{q}_{s}'
    mi.PAIR.clear(); mi.PAIR.update({F(a):mi.IX['Bone_'+b] for a,b in P.items()})
def fit(donor):
    """(the bones as rig.bones gives them, for each GH3 bone: its GH2 bone, and the turn and shift that take a point of the body to where it stands).
    Every joint is as far from the next as the body has it; limbs and fingers point as the donor's do, and the axes are the donor's."""
    D={n:w for n,(_,_,w) in mi.frame(donor).items()}; B=rig.bones(donor); own={F(k[5:-5]) for k in mi.PAIR}; at={F('pelvis'):D[F('pelvis')][3]}; way={}
    def stand(k):
        if k in way: return way[k]
        n=F(k); up=B[n][0][5:-5]
        if n not in at: R,t=stand(up); at[n]=D[n][3]@R+t
        c=CHILD.get(k)
        if k in TORSO or k=='head' or k[2:] in('ankle','toe'): R=np.eye(3) # upright, and the feet flat, as both are
        else:
            R=np.linalg.inv(D[n][:3])@B[n][2][:3]
            if c and F(c) in own:
                x=D[F(c)][3]-D[n][3]; y=B[F(c)][2][3]-B[n][2][3]; x=x/np.linalg.norm(x)@R; y=y/np.linalg.norm(y); w=np.cross(x,y); K=np.array([[0,w[2],-w[1]],[-w[2],0,w[0]],[w[1],-w[0],0]]); R=R@(np.eye(3)+K+K@K/(1+x@y))
        way[k]=(R,at[n]-D[n][3]@R); return way[k]
    for n in own: stand(n[5:-5])
    R,t=stand('head'); M={}; X=mi.IX; here=lambda n:mi.BIND[X[n]][3]@R+t
    lid={}; hair={}
    for s in 'LR':
        if f'Bone_Eyelid_Upper_{s}' in X: at[F(s+'-upperlid')]=here(f'Bone_Eyelid_Upper_{s}'); lid[f'Bone_Eyelid_Upper_{s}']=F(s+'-upperlid')
        if f'Bone_Brow_{s}' in X: at[F(s+'-brow1')]=here(f'Bone_Brow_{s}'); lid[f'Bone_Brow_{s}']=F(s+'-brow1')
    at[F('jaw')]=here('Bone_Jaw')
    if 'Bone_ACC_01' in X and F('hair-L') in B: # a lock that swings: on the side of the head it is on
        p=here('Bone_ACC_01'); k=min((F('hair-L'),F('hair-R')),key=lambda n:abs(B[n][2][3][0]-p[0])); at[k]=p; hair['Bone_ACC_01']=k
    inv={v:k for k,v in mi.PAIR.items()}
    for i,n in enumerate(mi.NAME):
        g=lid.get(n) or hair.get(n) or (F('jaw') if n in JAW else None)
        if g: M[i]=(g,R,t); continue
        j=i
        while j not in inv and j>=0: j=mi.REST[1][j]
        g=inv[j] if j>=0 else F('pelvis'); M[i]=(g,*stand(g[5:-5]))
    new={}; long=lambda s,a,b:np.linalg.norm(at[F(f'{s}-{b}')]-at[F(f'{s}-{a}')])/np.linalg.norm(B[F(f'{s}-{b}')][1][3])
    def get(n):
        if n in new: return new[n][2]
        p,l=B[n][:2]; up=get(p) if p in B else None; l=l.copy(); w=rig.mul(l,up) if up is not None else l; t=n[7:-5]
        if n in at: w=np.r_[B[n][2][:3],[at[n]]]; l=rig.mul(w,rig.inv(up)) if up is not None else w
        elif t in('upperTwist1','upperTwist2','foreTwist1','foreTwist2'):
            k=dict(upperTwist1=('clavicle','upperArm'),upperTwist2=('upperArm','foreArm'),foreTwist1=('upperArm','foreArm'),foreTwist2=('foreArm','hand'))[t]; l[3]=l[3]*long(n[5],*k); w=rig.mul(l,up)
        new[n]=(p,l,w); return w
    for n in B: get(n)
    for a,c in CHILD.items():
        if F(a) in own and F(c) in own: x,y=np.linalg.norm(D[F(c)][3]-D[F(a)][3]),np.linalg.norm(new[F(c)][2][3]-new[F(a)][2][3]); assert abs(x-y)<.02,(a,c,x,y)
    return new,M
def skin(who): return ngc.skin(open(G3+f'models+guitarists+{who}_1.skin.ps2','rb').read())
def colours(who):
    """its picture: the palette in order, the dots"""
    d=open(G3+f'models+guitarists+{who}_1.tex.ps2','rb').read(); p=np.frombuffer(d[0x1d0:0x5d0],'u1').reshape(256,4); q=p.copy()
    for k in range(0,256,32): q[k+8:k+16],q[k+16:k+24]=p[k+16:k+24],p[k+8:k+16]
    return q,np.frombuffer(d[0x5d0:0x5d0+262144],'u1').reshape(512,512),d[0x1d0:0x5d0],d[0x5d0:0x5d0+262144]
def posed(who,M):
    """its meshes stood as the donor stands, split in two: what has clear dots in its picture, and what has none"""
    pal,px,*_=colours(who); clear=pal[px][...,3]<64; out=[]; b=np.array([(i,j,5-i-j) for i in range(6) for j in range(6-i)])/5.
    for m in skin(who):
        p=np.array(m['p'])@A*S; n=np.array(m['n'])@A; u=np.array(m['uv']); u=np.where(u>8,u-16,u); P=np.zeros_like(p); N=np.zeros_like(n)
        for i,(bs,ws) in enumerate(zip(m['b'],m['w'])):
            for q,w in zip(bs,ws):
                if w>0: _,R,t=M[q]; P[i]+=w*(p[i]@R+t); N[i]+=w*(n[i]@R)
        t=np.array(m['t']); at=np.floor(np.einsum('kc,tcd->tkd',b,u[t])%1*512).astype(int)%512; cut=clear[at[...,1],at[...,0]].any(1)
        out+=[(k,dict(m,p=P/S@A.T,n=N@A.T,uv=u,t=t[q].tolist())) for k,q in((0,~cut),(1,cut)) if q.any()]
    return out
def hung(b,B0,B):
    """CharHair with each strand moved to where its bone now is"""
    r=milo.R(b); assert r.u32()==2; r.take(9+24); b=bytearray(b)
    for _ in range(r.u32()):
        root=r.str(); r.f(); d=B[root][2][3]-B0[root][2][3]
        for _ in range(r.u32()): o=r.o; q=np.array(r.f(3))+d; struct.pack_into('<3f',b,o,*q); r.str(); r.f(); r.u32(); r.str(); r.f(2)
        r.take(72)
    assert r.o==len(b)-1; return bytes(b)
def group(b,names):
    o=163; k,=struct.unpack_from('<I',b,o); assert k<200; r=milo.R(b,o+4); [r.str() for _ in range(k)]; return b[:o]+pu(len(names))+b''.join(map(ps,names))+b[r.o:]
def material(b,tex,cut):
    i=b.index(b'.tex'); s=next(q for q in range(i,0,-1) if struct.unpack_from('<I',b,q-4)[0]==i+4-q); b=b[:s-4]+ps(tex)+b[i+4:]
    return b[:13]+struct.pack('<I',1)+b[17:39]+bytes([cut])+b[40:]
def model(who,src,out):
    donor=WHO[who]; name=f'{ID}_{who}1'; x=milo.parse(gh2.read(src,own=True)); B0=rig.bones(x); B,M=fit(x); by=dict(zip([n for _,n in x.entries],x.bodies)); mi.bone_of=lambda i:M[i][0]
    d=milo.Dir(); d.version=24; d.cls,d.name,d.hash=x.cls,name,x.hash; d.entries=[]; d.bodies=[]
    def named(b):
        for a,z in [(donor,name)]+[(f'../../anims/{donor}_{k}.milo',f'../../anims/{name}_{k}.milo') for k in('main','ui','fret','strum')]+[(f'../../anims/{donor}_viseme.milo',f'../../../{donor}/anims/{donor}_viseme.milo')]: b=b.replace(ps(a),ps(z))
        return b
    d.root=named(x.root); put=lambda c,n,b:(d.entries.append((c,n)),d.bodies.append(b)); new=[]; shadow=[]; tris=0
    for cut,m in posed(who,M):
        for v,f,bs,_ in mi.pieces([m],B):
            n=f'{who}.{len(new)}.mesh'; new.append((n,mi.mesh(v,f,bs,B,f'{who}{"_cut" if cut else ""}.mat',n,name,float(cut)))); tris+=len(f)
            _,first,inv=np.unique(np.c_[np.round(v[:,:3]/2.2).astype(int),v[:,6:10].argmax(1)],axis=0,return_index=True,return_inverse=True); q=inv.reshape(-1)[f]; q=q[(q[:,0]!=q[:,1])&(q[:,1]!=q[:,2])&(q[:,0]!=q[:,2])]
            if len(q): n=f'{who}_shadow.{len(shadow)}.mesh'; shadow.append((n,mi.mesh(v[first],q,bs,B,'shadow.mat',n,name)))
    eyes=('L-eye.mesh','R-eye.mesh','eye-L.mesh','eye-R.mesh'); tex=next(n for c,n in x.entries if c=='Tex'); mat=next(n for c,n in x.entries if c=='Mat' and 'torso' in n)
    gone={n for c,n in x.entries if c=='Mesh' and not n.startswith(('bone_','spot_')) and n not in eyes}|{n for c,n in x.entries if c=='Tex' or c=='Mat' and n!='shadow.mat'}
    for (c,n),b in zip(x.entries,x.bodies):
        if n in gone: continue
        if n in eyes: # GH3 has them in the head's own picture; GH2's stay for what looks about, unseen
            r=milo.R(b); r.take(113); r.u32(); r.str(); r.u8(); r.str(); r.u32(); b=b[:r.o]+b'\0'+b[r.o+1:]
            for g in gone: b=b.replace(ps(g),ps(who+'.mat'))
        elif c in('Trans','Mesh') and n in B: b=mi.with_local(b,c,B[n][1],B[n][2])
        if c=='CharHair': b=hung(b,B0,B)
        if c=='Group': b=group(b,[q for q,_ in(shadow if 'shadow' in n else new)])
        for g in gone: assert ps(g) not in b,(n,g)
        put(c,n,named(b))
    pal,px=mi.edged(*colours(who)[2:]); like=by[tex]; r=milo.R(like); r.take(25); r.str(); tail=like[r.o:r.o+9]; r.o+=9; head=bytearray(like[r.o:r.o+32]); head[1]=8; struct.pack_into('<HHH',head,7,512,512,512)
    put('Tex',who+'.tex',like[:13]+struct.pack('<3I',512,512,8)+ps(who+'.png')+tail+bytes(head)+pal+px); put('Mat',who+'.mat',material(by[mat],who+'.tex',0)); put('Mat',who+'_cut.mat',material(by[mat],who+'.tex',1))
    for n,b in new+shadow: put('Mesh',n,b)
    assert len({n for _,n in d.entries})==len(d.entries); b=milo.write(d); open(out,'wb').write(b); print(name,len(b)>>10,'KB,',len(new),'meshes',tris,'triangles; of',donor,'textures in its material',by[mat].count(b'.tex'),by[mat].count(b'.cube')); return d,B
def pictures(who,out):
    import pics; from PIL import Image,ImageOps
    pics.K=G3+'images+'; pics.SWAP=1; up=lambda f:pics.load(f,256,256).transpose(Image.FLIP_TOP_BOTTOM); don=WHO[who]
    open(out+'highway.bmp','wb').write(pics.bmp(up(f'highway+highway_{who}_fm_01.img.ps2').resize((128,256),Image.LANCZOS),f'track/surfaces/gen/{don}_keep.bmp_ps2',8)); p=up(f'magphotos+photo_{who}_1.img.ps2'); L=[]
    for i,box in enumerate({'judy':((90,60,246,216),(134,70,206,142),(40,20,256,236),(118,100,218,200)),'xavier':((90,60,246,216),(122,66,198,142),(30,40,246,256),(110,100,220,210))}[who]):
        q=p.crop(box).resize((128,128),Image.LANCZOS); g=ImageOps.colorize(ImageOps.autocontrast(q.convert('L'),1),(0,0,0),(214,205,196),(98,90,82)); L.append(g); open(out+f'photo{i}.bmp','wb').write(pics.bmp(g,f'ui/image/og/gen/photo_{don}{i}_keep.bmp_ps2',4))
    return L
if __name__=='__main__':
    for who in sys.argv[1:] or WHO:
        person(who); O=T+f'pack_gh3/characters/{who}1/'; os.makedirs(O,exist_ok=True)
        for s,n in((WHO[who],'model'),(WHO[who]+'_ui','menu')): model(who,f'char/{WHO[who]}/og/gen/{s}.milo_ps2',O+n+'.milo')
        pictures(who,O)
